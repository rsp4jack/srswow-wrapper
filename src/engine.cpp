#include "engine.h"

#include <winver.h>

#include <cmath>
#include <cstdio>
#include <cstring>

namespace srs {

namespace {

constexpr uint32_t kWowBlock = 1024;
constexpr uint32_t kHpBlock = 128;

const GUID kIID_IUnknownLocal = {0x00000000, 0x0000, 0x0000,
                                 {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};

std::string hr_text(const char *what, HRESULT hr) {
   char buf[160];
   std::snprintf(buf, sizeof(buf), "%s failed (HRESULT 0x%08lX)", what,
                 static_cast<unsigned long>(hr));
   return std::string(buf);
}

std::string win_error_text(const char *what, DWORD e) {
   const char *hint = "";
   if (e == 193)
      hint = " [ERROR_BAD_EXE_FORMAT: wrong DLL bitness or corrupt image]";
   else if (e == 126)
      hint = " [ERROR_MOD_NOT_FOUND: a dependency DLL is missing]";
   else if (e == 2)
      hint = " [ERROR_FILE_NOT_FOUND]";
   else if (e == 5)
      hint = " [ERROR_ACCESS_DENIED]";
   char buf[320];
   std::snprintf(buf, sizeof(buf), "%s failed (Win32 error %lu)%s", what,
                 static_cast<unsigned long>(e), hint);
   return std::string(buf);
}

bool parse_guid(const char *s, GUID *g) {
   if (!s || !g)
      return false;
   while (*s == ' ' || *s == '\t')
      ++s;
   if (*s == '{')
      ++s;
   unsigned long d1 = 0;
   unsigned int d2 = 0, d3 = 0;
   unsigned int b[8] = {0};
   int n = std::sscanf(s, "%8lx-%4x-%4x-%2x%2x-%2x%2x%2x%2x%2x%2x", &d1, &d2, &d3,
                       &b[0], &b[1], &b[2], &b[3], &b[4], &b[5], &b[6], &b[7]);
   if (n != 11)
      return false;
   g->Data1 = static_cast<unsigned long>(d1);
   g->Data2 = static_cast<unsigned short>(d2);
   g->Data3 = static_cast<unsigned short>(d3);
   for (int i = 0; i < 8; ++i)
      g->Data4[i] = static_cast<unsigned char>(b[i]);
   return true;
}

int as_int(float v) {
   return static_cast<int>(v >= 0.0f ? v + 0.5f : v - 0.5f);
}

std::string file_version_text(const std::wstring &path) {
   if (path.empty())
      return std::string();
   DWORD dummy = 0;
   DWORD size = GetFileVersionInfoSizeW(path.c_str(), &dummy);
   if (size == 0)
      return std::string();
   std::vector<unsigned char> data(size);
   if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data()))
      return std::string();
   VS_FIXEDFILEINFO *ffi = nullptr;
   UINT len = 0;
   if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void **>(&ffi), &len) || !ffi ||
       len < sizeof(VS_FIXEDFILEINFO))
      return std::string();
   char buf[64];
   std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u", static_cast<unsigned>(HIWORD(ffi->dwFileVersionMS)),
                 static_cast<unsigned>(LOWORD(ffi->dwFileVersionMS)),
                 static_cast<unsigned>(HIWORD(ffi->dwFileVersionLS)),
                 static_cast<unsigned>(LOWORD(ffi->dwFileVersionLS)));
   return std::string(buf);
}

#define SRS_HR(expr)                                                                             \
   do {                                                                                          \
      HRESULT srs_hr_ = (expr);                                                                  \
      if (FAILED(srs_hr_)) {                                                                     \
         err = hr_text(#expr, srs_hr_);                                                          \
         return false;                                                                           \
      }                                                                                          \
   } while (0)

} // namespace

std::string wide_to_utf8(const std::wstring &s) {
   if (s.empty())
      return std::string();
   int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0,
                               nullptr, nullptr);
   if (n <= 0)
      return std::string();
   std::string out(static_cast<size_t>(n), '\0');
   WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n, nullptr,
                       nullptr);
   return out;
}

std::wstring utf8_to_wide(const std::string &s) {
   if (s.empty())
      return std::wstring();
   int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
   if (n <= 0)
      return std::wstring();
   std::wstring out(static_cast<size_t>(n), L'\0');
   MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n);
   return out;
}

std::wstring module_directory(HMODULE module) {
   std::vector<wchar_t> buf(32768);
   DWORD n = GetModuleFileNameW(module, buf.data(), static_cast<DWORD>(buf.size()));
   if (n == 0)
      return std::wstring();
   if (n >= buf.size())
      n = static_cast<DWORD>(buf.size() - 1);
   std::wstring path(buf.data(), n);
   size_t pos = path.find_last_of(L"\\/");
   if (pos == std::wstring::npos)
      return std::wstring();
   return path.substr(0, pos);
}

std::wstring path_join(const std::wstring &a, const std::wstring &b) {
   if (a.empty())
      return b;
   if (b.empty())
      return a;
   wchar_t last = a[a.size() - 1];
   if (last == L'\\' || last == L'/')
      return a + b;
   return a + L"\\" + b;
}

std::wstring engine_bundled_dll_dir(const std::wstring &plugin_dir) {
   return path_join(plugin_dir, L"engines");
}

Engine::Engine()
    : engine_id_(ENGINE_WOWHD), load_source_(0), loaded_(false), com_initialized_(false),
      mod_(nullptr), obj_(nullptr), wow_(nullptr), hp_(nullptr), tshd_(nullptr), tsxt_(nullptr),
      wowxt_(nullptr), rate_(44100) {
   std::memset(hp_ptrs_, 0, sizeof(hp_ptrs_));
   std::memset(tsxt_in_ptrs_, 0, sizeof(tsxt_in_ptrs_));
   std::memset(tsxt_out_ptrs_, 0, sizeof(tsxt_out_ptrs_));
}

Engine::~Engine() { unload(); }

void Engine::unload() {
   loaded_ = false;
   if (obj_) {
      IUnknown *unk = static_cast<IUnknown *>(obj_);
      unk->Release();
      obj_ = nullptr;
   }
   if (mod_) {
      FreeLibrary(mod_);
      mod_ = nullptr;
   }
   if (com_initialized_) {
      CoUninitialize();
      com_initialized_ = false;
   }
   wow_ = nullptr;
   hp_ = nullptr;
   tshd_ = nullptr;
   tsxt_ = nullptr;
   wowxt_ = nullptr;
   load_source_ = 0;
   loaded_path_.clear();
   in_tmp_.clear();
   out_tmp_.clear();
   hp_buf_.clear();
   tsxt_in_.clear();
   tsxt_out_.clear();
   std::memset(hp_ptrs_, 0, sizeof(hp_ptrs_));
   std::memset(tsxt_in_ptrs_, 0, sizeof(tsxt_in_ptrs_));
   std::memset(tsxt_out_ptrs_, 0, sizeof(tsxt_out_ptrs_));
}

std::string Engine::loaded_version() const {
   if (!loaded_ || !obj_)
      return std::string();
   std::wstring path = loaded_path_;
   if (load_source_ == 2) {
      /* COM object: locate the in-process DLL from the interface vtable. */
      void *vtable = *reinterpret_cast<void *const *>(obj_);
      HMODULE mod = nullptr;
      if (vtable &&
          GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(vtable), &mod) &&
          mod) {
         std::vector<wchar_t> buf(32768);
         DWORD n = GetModuleFileNameW(mod, buf.data(), static_cast<DWORD>(buf.size()));
         if (n > 0 && n < buf.size())
            path.assign(buf.data(), n);
      }
   }
   return file_version_text(path);
}

bool Engine::try_direct(const std::wstring &dll_path, std::string &err) {
   HMODULE mod = LoadLibraryW(dll_path.c_str());
   if (!mod) {
      err = win_error_text("LoadLibraryW", GetLastError()) + ": " + wide_to_utf8(dll_path);
      return false;
   }
   typedef HRESULT(STDMETHODCALLTYPE * DllGetClassObjectFn)(REFCLSID, REFIID, void **);
   DllGetClassObjectFn fn = reinterpret_cast<DllGetClassObjectFn>(
       reinterpret_cast<void *>(GetProcAddress(mod, "DllGetClassObject")));
   if (!fn) {
      FreeLibrary(mod);
      err = "DllGetClassObject export not found in " + wide_to_utf8(dll_path);
      return false;
   }
   const EngineDef *ed = engine_def(engine_id_);
   GUID clsid, iid;
   if (!ed || !parse_guid(ed->clsid, &clsid) || !parse_guid(ed->iid, &iid)) {
      FreeLibrary(mod);
      err = "internal error: invalid CLSID/IID in engine table";
      return false;
   }
   IClassFactory *factory = nullptr;
   HRESULT hr = fn(clsid, kIID_IUnknownLocal, reinterpret_cast<void **>(&factory));
   if (FAILED(hr) || !factory) {
      FreeLibrary(mod);
      err = hr_text("DllGetClassObject", hr);
      return false;
   }
   void *obj = nullptr;
   hr = factory->CreateInstance(nullptr, iid, &obj);
   factory->Release();
   if (FAILED(hr) || !obj) {
      FreeLibrary(mod);
      err = hr_text("IClassFactory::CreateInstance", hr);
      return false;
   }
   mod_ = mod;
   obj_ = obj;
   loaded_path_ = dll_path;
   load_source_ = 1;
   return true;
}

bool Engine::try_com(std::string &err) {
   const EngineDef *ed = engine_def(engine_id_);
   GUID clsid, iid;
   if (!ed || !parse_guid(ed->clsid, &clsid) || !parse_guid(ed->iid, &iid)) {
      err = "internal error: invalid CLSID/IID in engine table";
      return false;
   }
   HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
   bool initialized = false;
   if (co == S_OK || co == S_FALSE) {
      initialized = true;
   } else if (co == RPC_E_CHANGED_MODE) {
      /* COM already initialized on this thread with a different model. */
   } else {
      err = hr_text("CoInitializeEx", co);
      return false;
   }
   void *obj = nullptr;
   HRESULT hr = CoCreateInstance(clsid, nullptr, CLSCTX_INPROC_SERVER, iid, &obj);
   if (FAILED(hr) || !obj) {
      if (initialized)
         CoUninitialize();
      err = hr_text("CoCreateInstance", hr) + " (CLSID " + ed->clsid +
            "; is the engine registered?)";
      return false;
   }
   obj_ = obj;
   mod_ = nullptr;
   com_initialized_ = initialized;
   load_source_ = 2;
   loaded_path_ = L"COM " + utf8_to_wide(ed->clsid);
   return true;
}

bool Engine::load_in_process(int engine_id, int load_mode, const std::wstring &explicit_path,
                             uint32_t sample_rate, const double *clap_values,
                             const std::wstring &plugin_dir, std::string &err) {
   engine_id_ = engine_id;
   rate_ = sample_rate;
   const EngineDef *ed = engine_def(engine_id_);
   if (!ed) {
      err = "invalid engine id";
      return false;
   }
#ifdef _WIN64
   const char *dll_name = ed->win64_dll;
#else
   const char *dll_name = ed->win32_dll;
#endif
   if (!dll_name || !dll_name[0]) {
      err = "engine has no in-process DLL for this architecture";
      return false;
   }
   std::wstring bundled = path_join(engine_bundled_dll_dir(plugin_dir), utf8_to_wide(dll_name));

   if (load_mode == LOAD_COM) {
      if (!try_com(err))
         return false;
   } else if (load_mode == LOAD_PATH) {
      std::wstring path = explicit_path.empty() ? bundled : explicit_path;
      if (!try_direct(path, err))
         return false;
   } else {
      std::wstring path = explicit_path.empty() ? bundled : explicit_path;
      std::string e1;
      if (!try_direct(path, e1)) {
         std::string e2;
         if (!try_com(e2)) {
            err = "direct load failed: " + e1 + "; COM fallback failed: " + e2;
            return false;
         }
      }
   }

   switch (engine_id_) {
   case ENGINE_WOWHD:
      wow_ = reinterpret_cast<ISRS_WOWHD *>(obj_);
      break;
   case ENGINE_HP360:
      hp_ = reinterpret_cast<ISRS_HP360 *>(obj_);
      break;
   case ENGINE_TSHD:
      tshd_ = reinterpret_cast<ISRS_TruSurroundHD *>(obj_);
      break;
   case ENGINE_TSXT:
      tsxt_ = reinterpret_cast<ISRSTruSurroundXTBlock *>(obj_);
      break;
   case ENGINE_WOWXT:
      wowxt_ = reinterpret_cast<ISRSWOWXT *>(obj_);
      break;
   default:
      err = "invalid engine id";
      unload();
      return false;
   }

   /* Preallocate everything used by process(); the audio path never allocates. */
   in_tmp_.resize(kWowBlock * 2);
   out_tmp_.resize(kWowBlock * 2);
   hp_buf_.assign(8 * kHpBlock, 0.0f);
   for (int c = 0; c < 8; ++c)
      hp_ptrs_[c] = hp_buf_.data() + c * kHpBlock;
   tsxt_in_.assign(7 * kWowBlock, 0.0f);
   tsxt_out_.assign(2 * kWowBlock, 0.0f);
   for (int c = 0; c < 7; ++c)
      tsxt_in_ptrs_[c] = tsxt_in_.data() + c * kWowBlock;
   for (int c = 0; c < 2; ++c)
      tsxt_out_ptrs_[c] = tsxt_out_.data() + c * kWowBlock;

   /* set_param_actual() requires loaded_ == true; clear it again via unload() on failure. */
   loaded_ = true;
   bool ok = false;
   if (engine_id_ == ENGINE_WOWXT) {
      /* InitializeWOW resets all properties (including SampleRate), so it must run first. */
      ok = true;
      HRESULT hr = wowxt_->InitializeWOW();
      if (FAILED(hr)) {
         err = hr_text("ISRSWOWXT::InitializeWOW", hr);
         ok = false;
      }
      if (ok)
         ok = set_sample_rate_prop(sample_rate, err);
      if (ok)
         ok = apply_all_defaults_or_values(clap_values, err);
   } else {
      ok = apply_all_defaults_or_values(clap_values, err);
      if (ok)
         ok = set_sample_rate_prop(sample_rate, err);
      // InitFormat writes the output mask. Restore the selected stereo rendering.
      if (ok && engine_id_ == ENGINE_TSHD)
         ok = set_param(0, clap_values ? clap_values[0] : 0, err);
   }
   if (!ok) {
      unload();
      return false;
   }
   loaded_ = true;
   return true;
}

bool Engine::load(int engine_id, int load_mode, const std::wstring &explicit_path,
                  uint32_t sample_rate, const double *clap_values,
                  const std::wstring &plugin_dir, std::string &err) {
   unload();
   const EngineDef *ed = engine_def(engine_id);
   if (!ed) {
      err = "invalid engine id";
      return false;
   }
   if (load_mode < LOAD_AUTO || load_mode > LOAD_COM)
      load_mode = LOAD_AUTO;

   return load_in_process(engine_id, load_mode, explicit_path, sample_rate, clap_values, plugin_dir,
                          err);
}

bool Engine::put_prop(int prop, float actual, std::string &err) {
   const int iv = as_int(actual);
   switch (engine_id_) {
   case ENGINE_WOWHD:
      switch (prop) {
      case 0: SRS_HR(wow_->put_SampleRate(static_cast<uint32_t>(iv))); return true;
      case 1: SRS_HR(wow_->put_Enable(iv)); return true;
      case 2: SRS_HR(wow_->put_SRSEnable(iv)); return true;
      case 3: SRS_HR(wow_->put_LimiterEnable(iv)); return true;
      case 4: SRS_HR(wow_->put_HighBitRate(iv)); return true;
      case 5: SRS_HR(wow_->put_TruBassSpeakerSize(iv)); return true;
      case 6: SRS_HR(wow_->put_SRSSpeakerSize(iv)); return true;
      case 7: SRS_HR(wow_->put_SRSMode(iv)); return true;
      case 8: SRS_HR(wow_->put_FocusLevel(actual)); return true;
      case 9: SRS_HR(wow_->put_CenterLevel(actual)); return true;
      case 10: SRS_HR(wow_->put_SpaceLevel(actual)); return true;
      case 11: SRS_HR(wow_->put_TruBassLevel(actual)); return true;
      case 12: SRS_HR(wow_->put_DefinitionLevel(actual)); return true;
      case 13: SRS_HR(wow_->put_LimiterLevel(actual)); return true;
      case 14: SRS_HR(wow_->put_InputGain(actual)); return true;
      case 15: SRS_HR(wow_->put_OutputGain(actual)); return true;
      default: break;
      }
      break;
   case ENGINE_HP360:
      switch (prop) {
      case 0: SRS_HR(hp_->put_Enable(iv)); return true;
      case 1: SRS_HR(hp_->put_InputGain(actual)); return true;
      case 2: SRS_HR(hp_->put_OutputGain(actual)); return true;
      case 3: SRS_HR(hp_->put_BypassGain(actual)); return true;
      case 4: SRS_HR(hp_->put_InputMode(iv)); return true;
      case 5: SRS_HR(hp_->put_TruBassEnable(iv)); return true;
      case 6: SRS_HR(hp_->put_TruBassControl(actual)); return true;
      case 7: SRS_HR(hp_->put_TruBassSpeakerSize(iv)); return true;
      case 8: SRS_HR(hp_->put_HeadphoneEnable(iv)); return true;
      case 9: SRS_HR(hp_->put_DefinitionEnable(iv)); return true;
      case 10: SRS_HR(hp_->put_DefinitionControl(actual)); return true;
      case 11: SRS_HR(hp_->put_DialogClarityEnable(iv)); return true;
      case 12: SRS_HR(hp_->put_DialogClarityControl(actual)); return true;
      default: break;
      }
      break;
   case ENGINE_TSHD:
      switch (prop) {
      case 0: SRS_HR(tshd_->put_OutputMode(iv)); return true;
      case 1: SRS_HR(tshd_->put_Enable(iv)); return true;
      case 2: SRS_HR(tshd_->put_InputGain(actual)); return true;
      case 3: SRS_HR(tshd_->put_OutputGain(actual)); return true;
      case 4: SRS_HR(tshd_->put_BypassGain(actual)); return true;
      case 5: SRS_HR(tshd_->put_InputMode(iv)); return true;
      case 6: SRS_HR(tshd_->put_SurroundLevelControl(actual)); return true;
      case 7: SRS_HR(tshd_->put_TruBassFrontEnable(iv)); return true;
      case 8: SRS_HR(tshd_->put_TruBassFrontControl(actual)); return true;
      case 9: SRS_HR(tshd_->put_TruBassFrontSpeakerSize(iv)); return true;
      case 10: SRS_HR(tshd_->put_TrubassSubwooferEnable(iv)); return true;
      case 11: SRS_HR(tshd_->put_TruBassSubwooferControl(actual)); return true;
      case 12: SRS_HR(tshd_->put_TruBassSubwooferSpeakerSize(iv)); return true;
      case 13: SRS_HR(tshd_->put_TruBassSubwooferCrossover(iv)); return true;
      case 14: SRS_HR(tshd_->put_DefinitionFrontEnable(iv)); return true;
      case 15: SRS_HR(tshd_->put_DefinitionFrontControl(actual)); return true;
      case 16: SRS_HR(tshd_->put_DefinitionCenterEnable(iv)); return true;
      case 17: SRS_HR(tshd_->put_DefinitionCenterControl(actual)); return true;
      case 18: SRS_HR(tshd_->put_DialogClarityEnable(iv)); return true;
      case 19: SRS_HR(tshd_->put_DialogClarityControl(actual)); return true;
      case 20: SRS_HR(tshd_->put_WOWHDSRS3DEnable(iv)); return true;
      case 21: SRS_HR(tshd_->put_WOWHDSRS3DMode(iv)); return true;
      case 22: SRS_HR(tshd_->put_WOWHDSRS3DSpaceControl(actual)); return true;
      case 23: SRS_HR(tshd_->put_WOWHDSRS3DCenterControl(actual)); return true;
      case 24: SRS_HR(tshd_->put_WOWHDSRS3DHighBitRate(iv)); return true;
      case 25: SRS_HR(tshd_->put_WOWHDFOCUSEnable(iv)); return true;
      case 26: SRS_HR(tshd_->put_WOWHDFOCUSControl(actual)); return true;
      case 27: SRS_HR(tshd_->put_WOWHDLimiterEnable(iv)); return true;
      case 28: SRS_HR(tshd_->put_WOWHDLimiterControl(actual)); return true;
      default: break;
      }
      break;
   case ENGINE_TSXT:
      switch (prop) {
      case 0: SRS_HR(tsxt_->put_TruSurroundMode(iv)); return true;
      case 1: SRS_HR(tsxt_->put_TSEnable(iv)); return true;
      case 2: SRS_HR(tsxt_->put_DialogClarityEnable(iv)); return true;
      case 3: SRS_HR(tsxt_->put_DialogClarityLevel(actual)); return true;
      case 4: SRS_HR(tsxt_->put_TBEnable(iv)); return true;
      case 5: SRS_HR(tsxt_->put_TBLevel(actual)); return true;
      case 6: SRS_HR(tsxt_->put_TBSpeakerSize(iv)); return true;
      case 7: SRS_HR(tsxt_->put_SampleRate(static_cast<uint32_t>(iv))); return true;
      case 8: SRS_HR(tsxt_->put_MatrixDecode(static_cast<int8_t>(iv))); return true;
      case 9: SRS_HR(tsxt_->put_Headphone(static_cast<int8_t>(iv))); return true;
      case 10: SRS_HR(tsxt_->put_OutputGain(actual)); return true;
      case 11: SRS_HR(tsxt_->put_InputGain(actual)); return true;
      default: break;
      }
      break;
   case ENGINE_WOWXT:
      switch (prop) {
      case 0: SRS_HR(wowxt_->put_Enable(iv)); return true;
      case 1: SRS_HR(wowxt_->put_InputGain(actual)); return true;
      case 2: SRS_HR(wowxt_->put_OutputGain(actual)); return true;
      case 3: SRS_HR(wowxt_->put_SampleRate(static_cast<uint32_t>(iv))); return true;
      case 4: SRS_HR(wowxt_->put_SRSEnable(iv)); return true;
      case 5: SRS_HR(wowxt_->put_SRSHeadphone(iv)); return true;
      case 6: SRS_HR(wowxt_->put_SRS3DMode(iv)); return true;
      case 7: SRS_HR(wowxt_->put_SRS3DLevel(actual)); return true;
      case 8: SRS_HR(wowxt_->put_TruBassEnable(iv)); return true;
      case 9: SRS_HR(wowxt_->put_TruBassSpeakerSize(iv)); return true;
      case 10: SRS_HR(wowxt_->put_TruBassLevel(actual)); return true;
      case 11: SRS_HR(wowxt_->put_TruBassTestModeEnable(iv)); return true;
      case 12: SRS_HR(wowxt_->put_FocusEnable(iv)); return true;
      case 13: SRS_HR(wowxt_->put_FocusLevel(actual)); return true;
      case 14: SRS_HR(wowxt_->put_LimiterEnable(iv)); return true;
      case 15: SRS_HR(wowxt_->put_LimiterLevel(actual)); return true;
      default: break;
      }
      break;
   default:
      break;
   }
   char buf[128];
   std::snprintf(buf, sizeof(buf), "unsupported engine property index %d", prop);
   err = buf;
   return false;
}

bool Engine::set_sample_rate_prop(uint32_t rate, std::string &err) {
   switch (engine_id_) {
   case ENGINE_WOWHD:
      SRS_HR(wow_->put_SampleRate(rate));
      return true;
   case ENGINE_HP360:
      SRS_HR(hp_->put_SampleRate(rate));
      return true;
   case ENGINE_TSHD:
      return init_format(rate, err);
   case ENGINE_TSXT:
      SRS_HR(tsxt_->put_SampleRate(rate));
      return true;
   case ENGINE_WOWXT:
      SRS_HR(wowxt_->put_SampleRate(rate));
      return true;
   default:
      err = "unsupported engine id for sample rate";
      return false;
   }
}

bool Engine::init_format(uint32_t rate, std::string &err) {
   /* Stereo in, stereo out. Channel masks follow the verified CLI table. */
   SRS_HR(tshd_->InitFormat(static_cast<float>(rate), 2, 0x3, 2, 0x3));
   return true;
}

bool Engine::apply_all_defaults_or_values(const double *clap_values, std::string &err) {
   const EngineDef *ed = engine_def(engine_id_);
   if (!ed) {
      err = "invalid engine id";
      return false;
   }
   for (int i = 0; i < ed->param_count; ++i) {
      const ParamDef &pd = ed->params[i];
      double v = clap_values ? clap_values[i] : default_param_value(pd);
      if (!set_param(pd.prop, v, err))
         return false;
   }
   return true;
}

bool Engine::set_param(int prop, double clap_value, std::string &err) {
   const EngineDef *ed = engine_def(engine_id_);
   if (!ed) {
      err = "invalid engine id";
      return false;
   }
   const ParamDef *found = nullptr;
   for (int i = 0; i < ed->param_count; ++i) {
      if (ed->params[i].prop == prop) {
         found = &ed->params[i];
         break;
      }
   }
   if (!found) {
      char buf[96];
      std::snprintf(buf, sizeof(buf), "unknown engine property index %d", prop);
      err = buf;
      return false;
   }
   float actual = 0.0f;
   if (found->kind == PARAM_BOOL) {
      actual = (clap_value >= 0.5) ? 1.0f : 0.0f;
   } else if (found->kind == PARAM_CHOICE) {
      actual = static_cast<float>(choice_prop_value(*found, clap_value));
   } else {
      actual = float_prop_value(*found, clap_value);
   }
   return set_param_actual(prop, actual, err);
}

bool Engine::set_param_actual(int prop, float actual_value, std::string &err) {
   if (!loaded_) {
      err = "engine is not loaded";
      return false;
   }
   return put_prop(prop, actual_value, err);
}

bool Engine::process(const float *in, float *out, uint32_t frames, std::string &err) {
   if (!loaded_) {
      err = "engine is not loaded";
      return false;
   }
   if (frames == 0)
      return true;

   switch (engine_id_) {
   case ENGINE_WOWHD:
      for (uint32_t off = 0; off < frames; off += kWowBlock) {
         uint32_t n = frames - off;
         if (n > kWowBlock)
            n = kWowBlock;
         float *dst = out + off * 2;
         std::memcpy(dst, in + off * 2, static_cast<size_t>(n) * 2 * sizeof(float));
         HRESULT hr = wow_->Process(dst, n);
         if (FAILED(hr)) {
            err = hr_text("ISRS_WOWHD::Process", hr);
            return false;
         }
      }
      return true;

   case ENGINE_HP360:
      for (uint32_t off = 0; off < frames; off += kHpBlock) {
         uint32_t n = frames - off;
         if (n > kHpBlock)
            n = kHpBlock;
         std::memset(hp_buf_.data(), 0, hp_buf_.size() * sizeof(float));
         float *l = hp_buf_.data();
         float *r = hp_buf_.data() + kHpBlock;
         for (uint32_t i = 0; i < n; ++i) {
            l[i] = in[(off + i) * 2];
            r[i] = in[(off + i) * 2 + 1];
         }
         HRESULT hr = hp_->Process(hp_ptrs_, static_cast<int>(n));
         if (FAILED(hr)) {
            err = hr_text("ISRS_HP360::Process", hr);
            return false;
         }
         for (uint32_t i = 0; i < n; ++i) {
            out[(off + i) * 2] = l[i];
            out[(off + i) * 2 + 1] = r[i];
         }
      }
      return true;

   case ENGINE_TSHD:
      for (uint32_t off = 0; off < frames; off += kWowBlock) {
         uint32_t n = frames - off;
         if (n > kWowBlock)
            n = kWowBlock;
         std::memcpy(in_tmp_.data(), in + off * 2, static_cast<size_t>(n) * 2 * sizeof(float));
         HRESULT hr = tshd_->Process(in_tmp_.data(), out_tmp_.data(), static_cast<int>(n));
         if (FAILED(hr)) {
            err = hr_text("ISRS_TruSurroundHD::Process", hr);
            return false;
         }
         std::memcpy(out + off * 2, out_tmp_.data(), static_cast<size_t>(n) * 2 * sizeof(float));
      }
      return true;

   case ENGINE_TSXT:
      for (uint32_t off = 0; off < frames; off += kWowBlock) {
         uint32_t n = frames - off;
         if (n > kWowBlock)
            n = kWowBlock;
         float *l = tsxt_in_.data();
         float *r = tsxt_in_.data() + kWowBlock;
         std::memset(tsxt_in_.data(), 0, tsxt_in_.size() * sizeof(float));
         for (uint32_t i = 0; i < n; ++i) {
            l[i] = in[(off + i) * 2];
            r[i] = in[(off + i) * 2 + 1];
         }
         HRESULT hr = tsxt_->TruSurroundXT(tsxt_in_ptrs_, tsxt_out_ptrs_, n);
         if (FAILED(hr)) {
            err = hr_text("ISRSTruSurroundXTBlock::TruSurroundXT", hr);
            return false;
         }
         const float *ol = tsxt_out_.data();
         const float *or_ = tsxt_out_.data() + kWowBlock;
         for (uint32_t i = 0; i < n; ++i) {
            out[(off + i) * 2] = ol[i];
            out[(off + i) * 2 + 1] = or_[i];
         }
      }
      return true;

   case ENGINE_WOWXT:
      for (uint32_t off = 0; off < frames; off += kWowBlock) {
         uint32_t n = frames - off;
         if (n > kWowBlock)
            n = kWowBlock;
         float *dst = out + off * 2;
         std::memcpy(dst, in + off * 2, static_cast<size_t>(n) * 2 * sizeof(float));
         HRESULT hr = wowxt_->Process(n, dst);
         if (FAILED(hr)) {
            err = hr_text("ISRSWOWXT::Process", hr);
            return false;
         }
      }
      return true;

   default:
      err = "unsupported engine id";
      return false;
   }
}

} // namespace srs
