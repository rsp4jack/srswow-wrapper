/*
 * srswow-bridge32.exe - 32-bit helper process that hosts SRS WOW XT
 * (COM_WOWXT.dll) on behalf of the 64-bit CLAP plugin.
 *
 * It is an ordinary console program (built with the console subsystem so it
 * starts without a window under CREATE_NO_WINDOW) and talks the binary
 * protocol from bridge_protocol.h over stdin/stdout.
 */
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "bridge_protocol.h"
#include "engine.h"
#include "engine_tables.h"

using namespace srs;
using namespace srsbridge;

namespace {

bool read_all(HANDLE h, void *data, uint32_t size, bool *eof_at_start) {
   uint8_t *p = static_cast<uint8_t *>(data);
   uint32_t done = 0;
   while (done < size) {
      DWORD got = 0;
      if (!ReadFile(h, p + done, size - done, &got, nullptr) || got == 0) {
         if (eof_at_start && done == 0)
            *eof_at_start = true;
         return false;
      }
      done += got;
   }
   return true;
}

bool write_all(HANDLE h, const void *data, uint32_t size) {
   const uint8_t *p = static_cast<const uint8_t *>(data);
   while (size > 0) {
      DWORD written = 0;
      if (!WriteFile(h, p, size, &written, nullptr) || written == 0)
         return false;
      p += written;
      size -= written;
   }
   return true;
}

bool send_reply(HANDLE hout, uint32_t status, const void *payload, uint32_t size) {
   ReplyHeader rh;
   rh.magic = kMagic;
   rh.status = status;
   rh.payload_size = size;
   if (!write_all(hout, &rh, sizeof(rh)))
      return false;
   if (size && payload && !write_all(hout, payload, size))
      return false;
   return true;
}

bool send_error(HANDLE hout, const std::string &text) {
   return send_reply(hout, kStatusError, text.data(), static_cast<uint32_t>(text.size()));
}

} // namespace

int main() {
   HANDLE hin = GetStdHandle(STD_INPUT_HANDLE);
   HANDLE hout = GetStdHandle(STD_OUTPUT_HANDLE);
   if (!hin || hin == INVALID_HANDLE_VALUE || !hout || hout == INVALID_HANDLE_VALUE)
      return 2;

   engine_tables_init();

   std::wstring exe_dir = module_directory(nullptr);
   Engine engine;

   std::vector<uint8_t> payload;
   std::vector<float> audio_in;
   std::vector<float> audio_out;
   audio_in.reserve(4096 * 2);
   audio_out.reserve(4096 * 2);

   for (;;) {
      RequestHeader req;
      bool eof = false;
      if (!read_all(hin, &req, sizeof(req), &eof))
         break;
      if (req.magic != kMagic || req.payload_size > kMaxPayload) {
         send_error(hout, "bad request header");
         break;
      }
      payload.resize(req.payload_size);
      if (req.payload_size) {
         bool dummy = false;
         if (!read_all(hin, payload.data(), req.payload_size, &dummy))
            break;
      }

      switch (req.cmd) {
      case CMD_INIT: {
         if (req.payload_size < sizeof(InitPayload)) {
            send_error(hout, "INIT payload too small");
            break;
         }
         InitPayload ip;
         std::memcpy(&ip, payload.data(), sizeof(ip));
         if (static_cast<uint64_t>(sizeof(InitPayload)) + ip.path_bytes != req.payload_size) {
            send_error(hout, "INIT payload size mismatch");
            break;
         }
         std::string path_utf8;
         if (ip.path_bytes) {
            path_utf8.assign(reinterpret_cast<const char *>(payload.data() + sizeof(InitPayload)),
                             ip.path_bytes);
         }
         std::wstring path = utf8_to_wide(path_utf8);
         std::string err;
         if (!engine.load(ENGINE_WOWXT, static_cast<int>(ip.load_mode), path, ip.sample_rate,
                          nullptr, exe_dir, err)) {
            send_error(hout, err.empty() ? "engine load failed" : err);
            break;
         }
         send_reply(hout, kStatusOk, nullptr, 0);
         break;
      }
      case CMD_SET_PARAM: {
         if (req.payload_size != sizeof(SetParamPayload)) {
            send_error(hout, "SET_PARAM payload size mismatch");
            break;
         }
         SetParamPayload sp;
         std::memcpy(&sp, payload.data(), sizeof(sp));
         std::string err;
         if (!engine.set_param_actual(static_cast<int>(sp.prop), sp.value, err)) {
            send_error(hout, err.empty() ? "set param failed" : err);
            break;
         }
         send_reply(hout, kStatusOk, nullptr, 0);
         break;
      }
      case CMD_PROCESS: {
         if (req.payload_size == 0 || (req.payload_size % (2u * sizeof(float))) != 0) {
            send_error(hout, "PROCESS payload size mismatch");
            break;
         }
         const uint32_t frames = req.payload_size / (2u * sizeof(float));
         audio_in.resize(static_cast<size_t>(frames) * 2);
         audio_out.resize(static_cast<size_t>(frames) * 2);
         std::memcpy(audio_in.data(), payload.data(), req.payload_size);
         std::string err;
         if (!engine.process(audio_in.data(), audio_out.data(), frames, err)) {
            send_error(hout, err.empty() ? "process failed" : err);
            break;
         }
         send_reply(hout, kStatusOk, audio_out.data(), req.payload_size);
         break;
      }
      case CMD_SHUTDOWN:
         send_reply(hout, kStatusOk, nullptr, 0);
         return 0;
      default:
         send_error(hout, "unknown command");
         break;
      }
   }
   return 0;
}
