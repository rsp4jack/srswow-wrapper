#include "bridge_client.h"
#include "bridge_protocol.h"
#include "engine.h"

#include <cstdio>
#include <cstring>

namespace srs {

using namespace srsbridge;

static_assert(sizeof(RequestHeader) == 12, "RequestHeader layout");
static_assert(sizeof(ReplyHeader) == 12, "ReplyHeader layout");
static_assert(sizeof(InitPayload) == 16, "InitPayload layout");
static_assert(sizeof(SetParamPayload) == 8, "SetParamPayload layout");

namespace {

bool write_all(HANDLE h, const void *data, uint32_t size, DWORD *win_err) {
   const uint8_t *p = static_cast<const uint8_t *>(data);
   while (size > 0) {
      DWORD written = 0;
      if (!WriteFile(h, p, size, &written, nullptr) || written == 0) {
         if (win_err)
            *win_err = GetLastError();
         return false;
      }
      p += written;
      size -= written;
   }
   return true;
}

bool read_all(HANDLE h, void *data, uint32_t size, DWORD *win_err) {
   uint8_t *p = static_cast<uint8_t *>(data);
   while (size > 0) {
      DWORD got = 0;
      if (!ReadFile(h, p, size, &got, nullptr) || got == 0) {
         if (win_err)
            *win_err = GetLastError();
         return false;
      }
      p += got;
      size -= got;
   }
   return true;
}

std::string win_error_text(const char *what, DWORD e) {
   char buf[256];
   std::snprintf(buf, sizeof(buf), "%s failed (Win32 error %lu)", what,
                 static_cast<unsigned long>(e));
   return std::string(buf);
}

} // namespace

BridgeClient::BridgeClient()
    : process_(nullptr), in_write_(nullptr), out_read_(nullptr), running_(false) {}

BridgeClient::~BridgeClient() { stop(); }

bool BridgeClient::is_running() const {
   return running_ && process_ && WaitForSingleObject(process_, 0) == WAIT_TIMEOUT;
}

bool BridgeClient::start(const std::wstring &helper_exe, std::string &err) {
   stop();
   SECURITY_ATTRIBUTES sa;
   std::memset(&sa, 0, sizeof(sa));
   sa.nLength = sizeof(sa);
   sa.bInheritHandle = TRUE;

   HANDLE in_r = nullptr, in_w = nullptr, out_r = nullptr, out_w = nullptr, nul = nullptr;
   if (!CreatePipe(&in_r, &in_w, &sa, 0)) {
      err = win_error_text("CreatePipe(stdin)", GetLastError());
      return false;
   }
   if (!SetHandleInformation(in_w, HANDLE_FLAG_INHERIT, 0) ||
       !CreatePipe(&out_r, &out_w, &sa, 0) ||
       !SetHandleInformation(out_r, HANDLE_FLAG_INHERIT, 0)) {
      DWORD e = GetLastError();
      CloseHandle(in_r);
      CloseHandle(in_w);
      if (out_r)
         CloseHandle(out_r);
      if (out_w)
         CloseHandle(out_w);
      err = win_error_text("CreatePipe(stdout)", e);
      return false;
   }
   nul = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                     OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

   STARTUPINFOW si;
   std::memset(&si, 0, sizeof(si));
   si.cb = sizeof(si);
   si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
   si.wShowWindow = SW_HIDE;
   si.hStdInput = in_r;
   si.hStdOutput = out_w;
   si.hStdError = (nul != INVALID_HANDLE_VALUE) ? nul : out_w;

   PROCESS_INFORMATION pi;
   std::memset(&pi, 0, sizeof(pi));
   std::wstring cmdline = L"\"" + helper_exe + L"\" --bridge";
   std::vector<wchar_t> cmd_buf(cmdline.begin(), cmdline.end());
   cmd_buf.push_back(L'\0');
   BOOL ok = CreateProcessW(helper_exe.c_str(), cmd_buf.data(), nullptr, nullptr, TRUE,
                            CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
   DWORD e = GetLastError();
   CloseHandle(in_r);
   CloseHandle(out_w);
   if (nul != INVALID_HANDLE_VALUE)
      CloseHandle(nul);
   if (!ok) {
      CloseHandle(in_w);
      CloseHandle(out_r);
      err = win_error_text("CreateProcessW(bridge32)", e) + ": " + wide_to_utf8(helper_exe);
      return false;
   }
   CloseHandle(pi.hThread);
   process_ = pi.hProcess;
   in_write_ = in_w;
   out_read_ = out_r;
   running_ = true;
   /* Chunks are at most 1024 frames (8 KiB), so these never grow on the audio path. */
   const size_t reserve_bytes = 64u * 1024u;
   if (tx_buf_.capacity() < reserve_bytes)
      tx_buf_.reserve(reserve_bytes);
   if (rx_buf_.capacity() < reserve_bytes)
      rx_buf_.reserve(reserve_bytes);
   return true;
}

void BridgeClient::stop() {
   if (in_write_ && running_) {
      RequestHeader hdr;
      hdr.magic = kMagic;
      hdr.cmd = CMD_SHUTDOWN;
      hdr.payload_size = 0;
      DWORD ignored = 0;
      write_all(in_write_, &hdr, sizeof(hdr), &ignored);
   }
   if (in_write_) {
      CloseHandle(in_write_);
      in_write_ = nullptr;
   }
   if (process_) {
      if (WaitForSingleObject(process_, 1500) == WAIT_TIMEOUT) {
         TerminateProcess(process_, 1);
         WaitForSingleObject(process_, 500);
      }
      CloseHandle(process_);
      process_ = nullptr;
   }
   if (out_read_) {
      CloseHandle(out_read_);
      out_read_ = nullptr;
   }
   running_ = false;
   tx_buf_.clear();
   rx_buf_.clear();
   payload_buf_.clear();
}

bool BridgeClient::control_cmd(uint32_t cmd, const void *payload, uint32_t payload_size,
                               std::string &err) {
   if (!running_ || !in_write_ || !out_read_) {
      err = "bridge process is not running";
      return false;
   }
   if (payload_size > kMaxPayload) {
      err = "bridge request payload too large";
      return false;
   }
   const uint32_t req_size = sizeof(RequestHeader) + payload_size;
   if (tx_buf_.size() < req_size)
      tx_buf_.resize(req_size);
   RequestHeader hdr;
   hdr.magic = kMagic;
   hdr.cmd = cmd;
   hdr.payload_size = payload_size;
   std::memcpy(tx_buf_.data(), &hdr, sizeof(hdr));
   if (payload_size && payload)
      std::memcpy(tx_buf_.data() + sizeof(hdr), payload, payload_size);

   DWORD we = 0;
   if (!write_all(in_write_, tx_buf_.data(), req_size, &we)) {
      running_ = false;
      err = win_error_text("bridge write", we);
      return false;
   }
   ReplyHeader rh;
   DWORD re = 0;
   if (!read_all(out_read_, &rh, sizeof(rh), &re)) {
      running_ = false;
      err = win_error_text("bridge read", re);
      return false;
   }
   if (rh.magic != kMagic || rh.payload_size > kMaxPayload) {
      err = "bridge protocol error in reply header";
      return false;
   }
   if (rx_buf_.size() < rh.payload_size)
      rx_buf_.resize(rh.payload_size);
   if (rh.payload_size && !read_all(out_read_, rx_buf_.data(), rh.payload_size, &re)) {
      running_ = false;
      err = win_error_text("bridge read payload", re);
      return false;
   }
   if (rh.status != kStatusOk) {
      err.assign(reinterpret_cast<const char *>(rx_buf_.data()), rh.payload_size);
      return false;
   }
   return true;
}

bool BridgeClient::init(uint32_t sample_rate, uint32_t load_mode,
                        const std::wstring &explicit_path, std::string &err) {
   std::string path_utf8 = wide_to_utf8(explicit_path);
   const uint32_t path_bytes = static_cast<uint32_t>(path_utf8.size());
   if (path_bytes > kMaxPayload - sizeof(InitPayload)) {
      err = "DLL path is too long";
      return false;
   }
   payload_buf_.resize(sizeof(InitPayload) + path_bytes);
   InitPayload ip;
   ip.sample_rate = sample_rate;
   ip.load_mode = load_mode;
   ip.path_bytes = path_bytes;
   ip.reserved = 0;
   std::memcpy(payload_buf_.data(), &ip, sizeof(ip));
   if (path_bytes)
      std::memcpy(payload_buf_.data() + sizeof(ip), path_utf8.data(), path_bytes);
   return control_cmd(CMD_INIT, payload_buf_.data(), static_cast<uint32_t>(payload_buf_.size()),
                      err);
}

bool BridgeClient::set_param(uint32_t prop, float actual_value, std::string &err) {
   SetParamPayload p;
   p.prop = prop;
   p.value = actual_value;
   return control_cmd(CMD_SET_PARAM, &p, sizeof(p), err);
}

bool BridgeClient::process(const float *in, float *out, uint32_t frames, std::string &err) {
   if (!running_ || !in_write_ || !out_read_) {
      err = "bridge process is not running";
      return false;
   }
   const uint64_t payload64 = static_cast<uint64_t>(frames) * 2u * sizeof(float);
   if (payload64 > kMaxPayload) {
      err = "audio block too large for bridge";
      return false;
   }
   const uint32_t payload = static_cast<uint32_t>(payload64);
   const uint32_t req_size = static_cast<uint32_t>(sizeof(RequestHeader)) + payload;
   if (tx_buf_.size() < req_size)
      tx_buf_.resize(req_size);
   RequestHeader hdr;
   hdr.magic = kMagic;
   hdr.cmd = CMD_PROCESS;
   hdr.payload_size = payload;
   std::memcpy(tx_buf_.data(), &hdr, sizeof(hdr));
   if (payload)
      std::memcpy(tx_buf_.data() + sizeof(hdr), in, payload);

   DWORD we = 0;
   if (!write_all(in_write_, tx_buf_.data(), req_size, &we)) {
      running_ = false;
      err = win_error_text("bridge audio write", we);
      return false;
   }
   ReplyHeader rh;
   DWORD re = 0;
   if (!read_all(out_read_, &rh, sizeof(rh), &re)) {
      running_ = false;
      err = win_error_text("bridge audio read", re);
      return false;
   }
   if (rh.magic != kMagic || rh.payload_size > kMaxPayload) {
      err = "bridge protocol error in audio reply";
      return false;
   }
   if (rx_buf_.size() < rh.payload_size)
      rx_buf_.resize(rh.payload_size);
   if (rh.payload_size && !read_all(out_read_, rx_buf_.data(), rh.payload_size, &re)) {
      running_ = false;
      err = win_error_text("bridge audio read payload", re);
      return false;
   }
   if (rh.status != kStatusOk) {
      err.assign(reinterpret_cast<const char *>(rx_buf_.data()), rh.payload_size);
      return false;
   }
   if (rh.payload_size != payload) {
      err = "bridge audio reply size mismatch";
      return false;
   }
   if (payload)
      std::memcpy(out, rx_buf_.data(), payload);
   return true;
}

} // namespace srs
