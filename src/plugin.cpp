#include "plugin.h"

#include <windows.h>

#include <clap/clap.h>
#include <clap/entry.h>
#include <clap/ext/audio-ports.h>
#include <clap/ext/gui.h>
#include <clap/ext/log.h>
#include <clap/ext/params.h>
#include <clap/ext/state.h>
#include <clap/factory/plugin-factory.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" IMAGE_DOS_HEADER __ImageBase;
namespace srs {

namespace {

const char *const kPluginId = "com.srswow.wrapper";
const char *const kPluginName = "SRSWOW Wrapper";
const char *const kPluginVersion = "1.0.0";
const char *const kPluginDescription =
    "Runtime-switchable wrapper for four SRS audio engines: SRS WOW HD, SRS Headphone 360, "
    "SRS TruSurround HD and SRS TruSurround XT (block entry). SRS WOW XT (COM_WOWXT) is "
    "disabled. Fixed stereo in/out. Each engine keeps its own parameter set and its own DLL/COM "
    "loading configuration.";

const char *const kFeatures[] = {
    CLAP_PLUGIN_FEATURE_AUDIO_EFFECT,
    CLAP_PLUGIN_FEATURE_STEREO,
    "srs",
    "spatial",
    "surround",
    nullptr};

const clap_plugin_descriptor_t kDescriptor = {
    CLAP_VERSION_INIT,
    kPluginId,
    kPluginName,
    "SRSWOW Wrapper project",
    "",
    "",
    "",
    kPluginVersion,
    kPluginDescription,
    kFeatures};

const char *const kStateMagic = "srswow-wrapper-state=1";
const char *const kLegacyStateMagic = "srswow-clap-state=1";
const wchar_t *const kIniName = L"SRSWOW-Wrapper.ini";
const wchar_t *const kLegacyIniName = L"SRSWOW-CLAP.ini";

/* ------------------------------------------------------------------ */
/* Small text helpers                                                 */
/* ------------------------------------------------------------------ */

std::string trim(const std::string &s) {
   size_t a = 0, b = s.size();
   while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n'))
      ++a;
   while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n'))
      --b;
   return s.substr(a, b - a);
}

std::string lower_ascii(std::string s) {
   for (size_t i = 0; i < s.size(); ++i) {
      if (s[i] >= 'A' && s[i] <= 'Z')
         s[i] = static_cast<char>(s[i] - 'A' + 'a');
   }
   return s;
}

bool iequals(const std::string &a, const char *b) {
   size_t n = std::strlen(b);
   if (a.size() != n)
      return false;
   for (size_t i = 0; i < n; ++i) {
      char ca = a[i], cb = b[i];
      if (ca >= 'A' && ca <= 'Z')
         ca = static_cast<char>(ca - 'A' + 'a');
      if (cb >= 'A' && cb <= 'Z')
         cb = static_cast<char>(cb - 'A' + 'a');
      if (ca != cb)
         return false;
   }
   return true;
}

bool parse_int_strict(const std::string &s, int *out) {
   std::string t = trim(s);
   if (t.empty())
      return false;
   char *end = nullptr;
   long v = std::strtol(t.c_str(), &end, 10);
   if (!end || *end != '\0')
      return false;
   if (out)
      *out = static_cast<int>(v);
   return true;
}

bool parse_mode(const std::string &s, int *mode) {
   std::string t = lower_ascii(trim(s));
   if (t == "auto") {
      *mode = LOAD_AUTO;
      return true;
   }
   if (t == "path" || t == "direct" || t == "dll") {
      *mode = LOAD_PATH;
      return true;
   }
   if (t == "com") {
      *mode = LOAD_COM;
      return true;
   }
   return false;
}

const char *mode_name(int mode) {
   switch (mode) {
   case LOAD_PATH:
      return "path";
   case LOAD_COM:
      return "com";
   default:
      return "auto";
   }
}

std::string hex_encode(const std::string &bytes) {
   static const char kHex[] = "0123456789abcdef";
   std::string out;
   out.reserve(bytes.size() * 2);
   for (size_t i = 0; i < bytes.size(); ++i) {
      unsigned char c = static_cast<unsigned char>(bytes[i]);
      out.push_back(kHex[c >> 4]);
      out.push_back(kHex[c & 0x0f]);
   }
   return out;
}

int hex_val(char c) {
   if (c >= '0' && c <= '9')
      return c - '0';
   if (c >= 'a' && c <= 'f')
      return c - 'a' + 10;
   if (c >= 'A' && c <= 'F')
      return c - 'A' + 10;
   return -1;
}

bool hex_decode(const std::string &hex, std::string *out) {
   out->clear();
   if (hex.size() % 2 != 0)
      return false;
   out->reserve(hex.size() / 2);
   for (size_t i = 0; i < hex.size(); i += 2) {
      int a = hex_val(hex[i]), b = hex_val(hex[i + 1]);
      if (a < 0 || b < 0)
         return false;
      out->push_back(static_cast<char>((a << 4) | b));
   }
   return true;
}

bool read_file_bytes(const std::wstring &path, std::string *out, DWORD max_size) {
   HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                          nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
   if (h == INVALID_HANDLE_VALUE)
      return false;
   LARGE_INTEGER size;
   size.QuadPart = 0;
   if (!GetFileSizeEx(h, &size) || size.QuadPart < 0 ||
       static_cast<uint64_t>(size.QuadPart) > max_size) {
      CloseHandle(h);
      return false;
   }
   out->resize(static_cast<size_t>(size.QuadPart));
   DWORD total = 0;
   while (total < out->size()) {
      DWORD got = 0;
      if (!ReadFile(h, &(*out)[total], static_cast<DWORD>(out->size() - total), &got, nullptr) ||
          got == 0) {
         CloseHandle(h);
         out->clear();
         return false;
      }
      total += got;
   }
   CloseHandle(h);
   return true;
}

std::string engine_index_from_key(const std::string &s) {
   if (s.size() == 1 && s[0] >= '0' && s[0] < '0' + ENGINE_COUNT) {
      const int e = s[0] - '0';
      return engine_available(e) ? s : std::string();
   }
   for (int e = 0; e < ENGINE_COUNT; ++e) {
      const EngineDef *ed = engine_def(e);
      if (ed && engine_available(e) && iequals(s, ed->id)) {
         char b[8];
         std::snprintf(b, sizeof(b), "%d", e);
         return std::string(b);
      }
   }
   return std::string();
}

int engine_index_from_name(const std::string &s) {
   std::string idx = engine_index_from_key(lower_ascii(s));
   if (idx.empty())
      return -1;
   return idx[0] - '0';
}

/* ------------------------------------------------------------------ */
/* Plugin implementation                                              */
/* ------------------------------------------------------------------ */

} // namespace

const char *Plugin::engine_name(int index) {
   const EngineDef *ed = engine_def(index);
   return ed ? ed->name : "";
}

const char *Plugin::engine_description(int index) {
   const EngineDef *ed = engine_def(index);
   return ed ? ed->description : "";
}

const char *Plugin::engine_short_name(int index) {
   const EngineDef *ed = engine_def(index);
   return ed ? ed->short_name : "";
}

Plugin::Plugin()
    : host_(nullptr), host_log_(nullptr), host_params_(nullptr), host_gui_(nullptr),
      cs_initialized_(false), initialized_(false), active_(false), sample_rate_(44100.0),
      min_frames_(0), max_frames_(0), engine_(ENGINE_WOWHD), engine_value_(0.0),
      pending_reload_(false), pending_engine_switch_(false), pending_notify_engine_(false),
      gui_(nullptr), gui_scale_(0.0), gui_floating_(false),
      scratch_frames_(0) {
   InitializeCriticalSection(&cs_);
   cs_initialized_ = true;
   std::memset(&plugin_, 0, sizeof(plugin_));
   plugin_.desc = &kDescriptor;
   plugin_.plugin_data = this;
   plugin_.init = &Plugin::cb_init;
   plugin_.destroy = &Plugin::cb_destroy;
   plugin_.activate = &Plugin::cb_activate;
   plugin_.deactivate = &Plugin::cb_deactivate;
   plugin_.start_processing = &Plugin::cb_start_processing;
   plugin_.stop_processing = &Plugin::cb_stop_processing;
   plugin_.reset = &Plugin::cb_reset;
   plugin_.process = &Plugin::cb_process;
   plugin_.get_extension = &Plugin::cb_get_extension;
   plugin_.on_main_thread = &Plugin::cb_on_main_thread;

   for (int e = 0; e < ENGINE_COUNT; ++e) {
      config_mode_[e] = LOAD_AUTO;
      for (int i = 0; i < kMaxEngineParams; ++i) {
         const ParamDef *pd = param_def(e, i);
         values_[e][i] = pd ? default_param_value(*pd) : 0.0;
      }
   }

   params_ext_.count = &Plugin::params_count;
   params_ext_.get_info = &Plugin::params_get_info;
   params_ext_.get_value = &Plugin::params_get_value;
   params_ext_.value_to_text = &Plugin::params_value_to_text;
   params_ext_.text_to_value = &Plugin::params_text_to_value;
   params_ext_.flush = &Plugin::params_flush;

   audio_ports_ext_.count = &Plugin::audio_ports_count;
   audio_ports_ext_.get = &Plugin::audio_ports_get;

   state_ext_.save = &Plugin::state_save;
   state_ext_.load = &Plugin::state_load;

   std::memset(&gui_ext_, 0, sizeof(gui_ext_));
   gui_ext_.is_api_supported = &Plugin::gui_is_api_supported;
   gui_ext_.get_preferred_api = &Plugin::gui_get_preferred_api;
   gui_ext_.create = &Plugin::gui_create;
   gui_ext_.destroy = &Plugin::gui_destroy;
   gui_ext_.set_scale = &Plugin::gui_set_scale;
   gui_ext_.get_size = &Plugin::gui_get_size;
   gui_ext_.can_resize = &Plugin::gui_can_resize;
   gui_ext_.get_resize_hints = &Plugin::gui_get_resize_hints;
   gui_ext_.adjust_size = &Plugin::gui_adjust_size;
   gui_ext_.set_size = &Plugin::gui_set_size;
   gui_ext_.set_parent = &Plugin::gui_set_parent;
   gui_ext_.set_transient = &Plugin::gui_set_transient;
   gui_ext_.suggest_title = &Plugin::gui_suggest_title;
   gui_ext_.show = &Plugin::gui_show;
   gui_ext_.hide = &Plugin::gui_hide;

   std::memset(&metadata_ext_, 0, sizeof(metadata_ext_));
   metadata_ext_.struct_size = sizeof(srs_metadata_t);
   metadata_ext_.version = SRS_CLAP_EXT_METADATA_VERSION;
   metadata_ext_.engine_count = ENGINE_COUNT;
   metadata_ext_.get_engine = &Plugin::meta_get_engine;
   metadata_ext_.get_param = &Plugin::meta_get_param;
   metadata_ext_.get_loading_status = &Plugin::meta_get_loading_status;

   ensure_scratch_locked(1024);
}

Plugin::~Plugin() {
   gui_destroy_win32(gui_);
   gui_ = nullptr;
   engine_obj_.unload();
   if (cs_initialized_) {
      DeleteCriticalSection(&cs_);
      cs_initialized_ = false;
   }
}

bool Plugin::init(const clap_host_t *host) {
   if (initialized_)
      return true;
   host_ = host;
   engine_tables_init();
   if (host_ && host_->get_extension) {
      host_log_ = static_cast<const clap_host_log_t *>(host_->get_extension(host_, CLAP_EXT_LOG));
      host_params_ =
          static_cast<const clap_host_params_t *>(host_->get_extension(host_, CLAP_EXT_PARAMS));
      host_gui_ = static_cast<const clap_host_gui_t *>(host_->get_extension(host_, CLAP_EXT_GUI));
   }
   plugin_dir_ = module_directory(reinterpret_cast<HMODULE>(&__ImageBase));

   EnterCriticalSection(&cs_);
   load_ini_locked();
   for (int e = 0; e < ENGINE_COUNT; ++e)
      approved_path_[e] = config_path_[e];
   reload_engine_locked();
   initialized_ = true;
   LeaveCriticalSection(&cs_);
   return true;
}

void Plugin::destroy() {
   gui_destroy_win32(gui_);
   gui_ = nullptr;
   EnterCriticalSection(&cs_);
   engine_obj_.unload();
   initialized_ = false;
   LeaveCriticalSection(&cs_);
}

void Plugin::ensure_scratch_locked(uint32_t frames) {
   if (frames < 1024)
      frames = 1024;
   if (scratch_frames_ >= frames)
      return;
   scratch_in_.resize(static_cast<size_t>(frames) * 2);
   scratch_out_.resize(static_cast<size_t>(frames) * 2);
   scratch_frames_ = frames;
}

void Plugin::log_locked(int severity, const std::string &msg) const {
   if (host_log_ && host_log_->log && host_)
      host_log_->log(host_, severity, msg.c_str());
}

void Plugin::log(int severity, const std::string &msg) const {
   log_locked(severity, msg);
}

void Plugin::request_flush() {
   if (!host_)
      return;
   if (host_params_ && host_params_->request_flush)
      host_params_->request_flush(host_);
   else if (host_->request_process)
      host_->request_process(host_);
}

void Plugin::refresh_gui() {
   if (gui_)
      gui_refresh_win32(gui_);
}

/* ------------------------------------------------------------------ */
/* INI and engine loading                                             */
/* ------------------------------------------------------------------ */

bool Plugin::read_ini_file_locked(const std::wstring &path) {
   std::string text;
   if (!read_file_bytes(path, &text, 4u * 1024u * 1024u))
      return false;
   if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
       static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF)
      text.erase(0, 3);
   size_t pos = 0;
   while (pos <= text.size()) {
      size_t nl = text.find('\n', pos);
      std::string line = (nl == std::string::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
      apply_ini_line_locked(line);
      if (nl == std::string::npos)
         break;
      pos = nl + 1;
   }
   return true;
}

void Plugin::apply_ini_line_locked(const std::string &line_in) {
   std::string line = trim(line_in);
   if (line.empty() || line[0] == '#' || line[0] == ';')
      return;
   size_t eq = line.find('=');
   if (eq == std::string::npos)
      return;
   std::string key = lower_ascii(trim(line.substr(0, eq)));
   std::string val = trim(line.substr(eq + 1));
   if (key == "engine") {
      int e = 0;
      if (parse_int_strict(val, &e) && e >= 0 && e < ENGINE_COUNT && engine_available(e)) {
         engine_ = e;
         engine_value_ = static_cast<double>(e);
      }
      return;
   }
   if (key.compare(0, 5, "mode.") == 0) {
      std::string which = engine_index_from_key(key.substr(5));
      int m = LOAD_AUTO;
      if (!which.empty() && parse_mode(val, &m))
         config_mode_[which[0] - '0'] = m;
      return;
   }
   if (key.compare(0, 5, "path.") == 0) {
      std::string which = engine_index_from_key(key.substr(5));
      if (!which.empty())
         config_path_[which[0] - '0'] = utf8_to_wide(val);
      return;
   }
}

void Plugin::load_ini_locked() {
   if (plugin_dir_.empty())
      return;
   std::wstring ini = path_join(plugin_dir_, kIniName);
   if (!read_ini_file_locked(ini))
      read_ini_file_locked(path_join(plugin_dir_, kLegacyIniName));
}

bool Plugin::reload_engine_locked() {
   const EngineDef *ed = engine_def(engine_);
   if (!ed)
      return false;
   if (!engine_available(engine_)) {
      engine_obj_.unload();
      status_ = "Engine disabled: " + std::string(ed->name) + " (dry passthrough active)";
      log_locked(CLAP_LOG_INFO, status_);
      return false;
   }
   uint32_t rate = sample_rate_ > 0.0 ? static_cast<uint32_t>(sample_rate_ + 0.5) : 44100u;
   if (rate == 0)
      rate = 44100u;
   std::string err;
   bool ok = false;
   // Project state is portable data, never implicit permission to load external code.
   if (config_mode_[engine_] != LOAD_COM && !config_path_[engine_].empty() &&
       config_path_[engine_] != approved_path_[engine_]) {
      engine_obj_.unload();
      err = "Review the restored DLL path and click Apply & Reload if trusted";
   } else {
      ok = engine_obj_.load(engine_, config_mode_[engine_], config_path_[engine_], rate,
                            values_[engine_], plugin_dir_, err);
   }
   char buf[768];
   if (ok) {
      const char *src = "direct DLL";
      std::string where = wide_to_utf8(engine_obj_.loaded_path());
      switch (engine_obj_.load_source()) {
      case 1:
         src = "direct DLL";
         break;
      case 2:
         src = "COM";
         break;
      default:
         src = "unknown";
         break;
      }
      std::string version = engine_obj_.loaded_version();
      if (version.empty())
         version = "unknown";
      std::snprintf(buf, sizeof(buf), "Loaded %s via %s (%s, DLL version %s) at %u Hz", ed->name,
                    src, where.c_str(), version.c_str(), static_cast<unsigned>(rate));
      status_ = buf;
      last_error_.clear();
      log_locked(CLAP_LOG_INFO, status_);
   } else {
      last_error_ = err;
      std::snprintf(buf, sizeof(buf), "Engine load failed for %s: %s (dry passthrough active)",
                    ed->name, err.c_str());
      status_ = buf;
      log_locked(CLAP_LOG_ERROR, status_);
   }
   return ok;
}

/* ------------------------------------------------------------------ */
/* Parameter helpers                                                  */
/* ------------------------------------------------------------------ */

bool Plugin::find_param_slot(clap_id id, int *engine_index, int *param_index) const {
   if (id < kParamIdBase)
      return false;
   uint32_t off = static_cast<uint32_t>(id - kParamIdBase);
   int e = static_cast<int>(off / kParamIdStride);
   int i = static_cast<int>(off % kParamIdStride);
   if (!param_def(e, i))
      return false;
   if (engine_index)
      *engine_index = e;
   if (param_index)
      *param_index = i;
   return true;
}

double Plugin::clamp_param(clap_id id, double value) const {
   if (id == kEngineParamId) {
      if (!(value >= 0.0))
         return 0.0;
      const int idx = static_cast<int>(std::floor(value + 0.5));
      if (idx < 0 || idx >= ENGINE_COUNT || !engine_available(idx))
         return static_cast<double>(ENGINE_WOWHD);
      return static_cast<double>(idx);
   }
   int e = -1, i = -1;
   if (!find_param_slot(id, &e, &i))
      return 0.0;
   const ParamDef *pd = param_def(e, i);
   return clamp_param_value(*pd, value);
}

void Plugin::set_engine_locked(int engine_index) {
   if (engine_index < 0 || engine_index >= ENGINE_COUNT || !engine_available(engine_index))
      engine_index = ENGINE_WOWHD;
   engine_ = engine_index;
   engine_value_ = static_cast<double>(engine_index);
}

void Plugin::set_param_locked(clap_id id, double value, bool notify) {
   if (id == kEngineParamId) {
      int idx = static_cast<int>(clamp_param(id, value));
      bool changed = idx != engine_;
      engine_ = idx;
      engine_value_ = static_cast<double>(idx);
      if (changed) {
         pending_reload_ = false;
         pending_engine_switch_ = false;
         reload_engine_locked();
         if (notify)
            pending_notify_engine_ = true;
      }
      return;
   }
   int e = -1, i = -1;
   if (!find_param_slot(id, &e, &i))
      return;
   const ParamDef *pd = param_def(e, i);
   double v = clamp_param_value(*pd, value);
   bool changed = values_[e][i] != v;
   values_[e][i] = v;
   if (changed && notify)
      pending_values_[e][i] = true;
   if (changed && !pending_reload_) {
      /* Apply to whichever engine is actually loaded. While a deferred engine
       * switch is pending, the old engine keeps processing (and accepts its own
       * parameter edits) until the main-thread reload swaps engines. */
      if (engine_obj_.is_loaded() && engine_obj_.engine_id() == e) {
         std::string err;
         if (!engine_obj_.set_param(pd->prop, v, err)) {
            last_error_ = err;
            status_ = "Parameter update failed for " + std::string(pd->clap_name) + ": " + err;
            log_locked(CLAP_LOG_ERROR, status_);
         }
      }
   }
}

void Plugin::handle_event_locked(const clap_event_header_t *ev, bool defer_engine,
                                 bool *need_callback) {
   if (!ev)
      return;
   if (ev->space_id != CLAP_CORE_EVENT_SPACE_ID || ev->type != CLAP_EVENT_PARAM_VALUE)
      return;
   if (ev->size < sizeof(clap_event_param_value_t))
      return;
   const clap_event_param_value_t *pv = reinterpret_cast<const clap_event_param_value_t *>(ev);
   if (pv->param_id == kEngineParamId) {
      int idx = static_cast<int>(clamp_param(kEngineParamId, pv->value));
      if (idx != engine_) {
         engine_ = idx;
         engine_value_ = static_cast<double>(idx);
         if (defer_engine) {
            /* Keep processing with the currently loaded engine until the main
             * thread performs the reload; do not force dry passthrough. */
            bool was_pending = pending_engine_switch_;
            pending_engine_switch_ = true;
            if (!was_pending && need_callback)
               *need_callback = true;
         } else {
            pending_reload_ = false;
            pending_engine_switch_ = false;
            reload_engine_locked();
         }
      } else {
         engine_value_ = static_cast<double>(idx);
      }
   } else {
      set_param_locked(pv->param_id, pv->value, false);
   }
}

static void emit_value(const clap_output_events_t *out, uint32_t time, clap_id id, double value) {

   clap_event_param_gesture_t g;
   std::memset(&g, 0, sizeof(g));
   g.header.size = sizeof(g);
   g.header.time = time;
   g.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
   g.header.type = CLAP_EVENT_PARAM_GESTURE_BEGIN;
   g.param_id = id;
   out->try_push(out, &g.header);

   clap_event_param_value_t pv;
   std::memset(&pv, 0, sizeof(pv));
   pv.header.size = sizeof(pv);
   pv.header.time = time;
   pv.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
   pv.header.type = CLAP_EVENT_PARAM_VALUE;
   pv.param_id = id;
   pv.cookie = nullptr;
   pv.note_id = -1;
   pv.port_index = -1;
   pv.channel = -1;
   pv.key = -1;
   pv.value = value;
   out->try_push(out, &pv.header);

   g.header.type = CLAP_EVENT_PARAM_GESTURE_END;
   out->try_push(out, &g.header);
}

void Plugin::emit_pending_locked(const clap_output_events_t *out, uint32_t time) {
   if (!out || !out->try_push)
      return;
   if (pending_notify_engine_) {
      emit_value(out, time, kEngineParamId, engine_value_);
      pending_notify_engine_ = false;
   }
   for (int e = 0; e < ENGINE_COUNT; ++e)
      for (int i = 0; i < engine_def(e)->param_count; ++i)
         if (pending_values_[e][i]) {
            emit_value(out, time, param_id(e, i), values_[e][i]);
            pending_values_[e][i] = false;
         }
}

/* ------------------------------------------------------------------ */
/* CLAP plugin callbacks                                              */
/* ------------------------------------------------------------------ */

bool CLAP_ABI Plugin::cb_init(const clap_plugin_t *plugin) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   return p ? p->init(p->host_) : false;
}

void CLAP_ABI Plugin::cb_destroy(const clap_plugin_t *plugin) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   if (p) {
      p->destroy();
      delete p;
   }
}

bool CLAP_ABI Plugin::cb_activate(const clap_plugin_t *plugin, double sample_rate,
                                  uint32_t min_frames_count, uint32_t max_frames_count) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   if (!p)
      return false;
   bool refresh = false;
   EnterCriticalSection(&p->cs_);
   p->sample_rate_ = sample_rate > 0.0 ? sample_rate : 44100.0;
   p->min_frames_ = min_frames_count;
   p->max_frames_ = max_frames_count;
   p->ensure_scratch_locked(max_frames_count > 1024 ? max_frames_count : 1024);
   p->pending_reload_ = false;
   p->pending_engine_switch_ = false;
   p->reload_engine_locked();
   p->active_ = true;
   refresh = true;
   LeaveCriticalSection(&p->cs_);
   if (refresh)
      p->refresh_gui();
   return true;
}

void CLAP_ABI Plugin::cb_deactivate(const clap_plugin_t *plugin) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   if (!p)
      return;
   EnterCriticalSection(&p->cs_);
   p->active_ = false;
   LeaveCriticalSection(&p->cs_);
   p->refresh_gui();
}

bool CLAP_ABI Plugin::cb_start_processing(const clap_plugin_t *plugin) {
   (void)plugin;
   return true;
}

void CLAP_ABI Plugin::cb_stop_processing(const clap_plugin_t *plugin) { (void)plugin; }

void CLAP_ABI Plugin::cb_reset(const clap_plugin_t *plugin) {
   /* The SRS engines expose no reset API.  Parameter values are preserved;
      the host can deactivate/activate to force a fresh engine instance. */
   (void)plugin;
}

clap_process_status CLAP_ABI Plugin::cb_process(const clap_plugin_t *plugin,
                                                const clap_process_t *process) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   if (!p || !process)
      return CLAP_PROCESS_ERROR;

   bool need_callback = false;
   EnterCriticalSection(&p->cs_);

   if (process->in_events && process->in_events->size && process->in_events->get) {
      const uint32_t count = process->in_events->size(process->in_events);
      for (uint32_t i = 0; i < count; ++i) {
         const clap_event_header_t *ev = process->in_events->get(process->in_events, i);
         p->handle_event_locked(ev, true, &need_callback);
      }
   }
   p->emit_pending_locked(process->out_events, 0);

   const uint32_t frames = process->frames_count;
   const clap_audio_buffer_t *in =
       (process->audio_inputs_count > 0 && process->audio_inputs) ? &process->audio_inputs[0]
                                                                  : nullptr;
   clap_audio_buffer_t *out =
       (process->audio_outputs_count > 0 && process->audio_outputs) ? &process->audio_outputs[0]
                                                                    : nullptr;

   if (out && out->data32 && out->channel_count >= 1 && frames > 0) {
      const bool have_in = in && in->data32 && in->channel_count >= 1;
      const float *inL = have_in ? in->data32[0] : nullptr;
      const float *inR = (have_in && in->channel_count >= 2) ? in->data32[1] : inL;
      const bool in_const_l = have_in && (in->constant_mask & 1u) != 0;
      const bool in_const_r =
          have_in && in->channel_count >= 2 && (in->constant_mask & 2u) != 0;
      const float const_l = (in_const_l && inL) ? inL[0] : 0.0f;
      const float const_r = (in_const_r && inR) ? inR[0] : const_l;
      float *outL = out->data32[0];
      float *outR = out->channel_count >= 2 ? out->data32[1] : out->data32[0];

      const uint32_t cap = p->scratch_frames_ > 0 ? p->scratch_frames_ : 1;
      float *sbuf_in = p->scratch_in_.empty() ? nullptr : p->scratch_in_.data();
      float *sbuf_out = p->scratch_out_.empty() ? nullptr : p->scratch_out_.data();

      for (uint32_t off = 0; off < frames; off += cap) {
         uint32_t n = frames - off;
         if (n > cap)
            n = cap;
         /* A pending engine switch does not disable processing: the old engine
          * keeps running until cb_on_main_thread() reloads the new one. */
         const bool can_process = p->engine_obj_.is_loaded() && !p->pending_reload_;
         if (sbuf_in && sbuf_out) {
            for (uint32_t i = 0; i < n; ++i) {
               float l = have_in ? (in_const_l ? const_l : inL[off + i]) : 0.0f;
               float r = have_in ? (in_const_r ? const_r : inR[off + i]) : 0.0f;
               sbuf_in[i * 2] = l;
               sbuf_in[i * 2 + 1] = r;
            }
            if (can_process) {
               std::string err;
               if (!p->engine_obj_.process(sbuf_in, sbuf_out, n, err)) {
                  p->last_error_ = err;
                  p->status_ = "Engine process error: " + err + " (dry passthrough)";
                  p->log_locked(CLAP_LOG_ERROR, p->status_);
                  if (!p->pending_reload_) {
                     p->pending_reload_ = true;
                     need_callback = true;
                  }
                  std::memcpy(sbuf_out, sbuf_in, static_cast<size_t>(n) * 2 * sizeof(float));
               }
            } else {
               std::memcpy(sbuf_out, sbuf_in, static_cast<size_t>(n) * 2 * sizeof(float));
            }
            for (uint32_t i = 0; i < n; ++i) {
               outL[off + i] = sbuf_out[i * 2];
               outR[off + i] = sbuf_out[i * 2 + 1];
            }
         } else {
            for (uint32_t i = 0; i < n; ++i) {
               outL[off + i] = 0.0f;
               outR[off + i] = 0.0f;
            }
         }
      }
      out->constant_mask = 0;
   }

   LeaveCriticalSection(&p->cs_);

   if (need_callback && p->host_ && p->host_->request_callback)
      p->host_->request_callback(p->host_);
   return CLAP_PROCESS_CONTINUE;
}

const void *CLAP_ABI Plugin::cb_get_extension(const clap_plugin_t *plugin, const char *id) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   if (!p || !id)
      return nullptr;
   if (std::strcmp(id, CLAP_EXT_PARAMS) == 0)
      return &p->params_ext_;
   if (std::strcmp(id, CLAP_EXT_AUDIO_PORTS) == 0)
      return &p->audio_ports_ext_;
   if (std::strcmp(id, CLAP_EXT_STATE) == 0)
      return &p->state_ext_;
   if (std::strcmp(id, CLAP_EXT_GUI) == 0)
      return &p->gui_ext_;
   if (std::strcmp(id, SRS_CLAP_EXT_METADATA) == 0)
      return &p->metadata_ext_;
   return nullptr;
}

void CLAP_ABI Plugin::cb_on_main_thread(const clap_plugin_t *plugin) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   if (!p)
      return;
   bool changed = false;
   bool need_reload = false;
   EnterCriticalSection(&p->cs_);
   if (p->pending_reload_) {
      p->pending_reload_ = false;
      need_reload = true;
      changed = true;
   }
   if (p->pending_engine_switch_) {
      p->pending_engine_switch_ = false;
      changed = true;
      if (!p->engine_obj_.is_loaded() || p->engine_obj_.engine_id() != p->engine_)
         need_reload = true;
   }
   if (need_reload)
      p->reload_engine_locked();
   LeaveCriticalSection(&p->cs_);
   if (changed)
      p->refresh_gui();
}

/* ------------------------------------------------------------------ */
/* Params extension                                                   */
/* ------------------------------------------------------------------ */

uint32_t CLAP_ABI Plugin::params_count(const clap_plugin_t *plugin) {
   (void)plugin;
   return static_cast<uint32_t>(kTotalParams);
}

bool CLAP_ABI Plugin::params_get_info(const clap_plugin_t *plugin, uint32_t param_index,
                                      clap_param_info_t *param_info) {
   if (!plugin || !param_info)
      return false;
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   std::memset(param_info, 0, sizeof(*param_info));
   if (param_index == 0) {
      param_info->id = kEngineParamId;
      param_info->flags = CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_ENUM;
      std::snprintf(param_info->name, sizeof(param_info->name), "Engine (choice)");
      std::snprintf(param_info->module, sizeof(param_info->module), "Engine");
      param_info->min_value = 0.0;
      param_info->max_value = static_cast<double>(last_available_engine());
      param_info->default_value = 0.0;
      return true;
   }
   uint32_t idx = param_index - 1;
   int e = -1, i = -1;
   for (int ee = 0; ee < ENGINE_COUNT; ++ee) {
      const EngineDef *ed = engine_def(ee);
      if (idx < static_cast<uint32_t>(ed->param_count)) {
         e = ee;
         i = static_cast<int>(idx);
         break;
      }
      idx -= static_cast<uint32_t>(ed->param_count);
   }
   if (e < 0)
      return false;
   const EngineDef *ed = engine_def(e);
   const ParamDef *pd = param_def(e, i);
   clap_param_info_flags flags = 0;
   if (pd->kind == PARAM_BOOL || pd->kind == PARAM_CHOICE)
      flags |= CLAP_PARAM_IS_STEPPED;
   if (pd->kind == PARAM_CHOICE)
      flags |= CLAP_PARAM_IS_ENUM;
   flags |= CLAP_PARAM_IS_AUTOMATABLE;
   param_info->id = param_id(e, i);
   param_info->flags = flags;
   std::snprintf(param_info->name, sizeof(param_info->name), "%s", pd->display_name);
   std::snprintf(param_info->module, sizeof(param_info->module), "%s", ed->module);
   param_info->min_value = pd->min_value;
   param_info->max_value = pd->max_value;
   param_info->default_value = default_param_value(*pd);
   (void)p;
   return true;
}

bool CLAP_ABI Plugin::params_get_value(const clap_plugin_t *plugin, clap_id param_id,
                                       double *out_value) {
   if (!plugin || !out_value)
      return false;
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   bool ok = false;
   EnterCriticalSection(&p->cs_);
   if (param_id == kEngineParamId) {
      *out_value = p->engine_value_;
      ok = true;
   } else {
      int e = -1, i = -1;
      if (p->find_param_slot(param_id, &e, &i)) {
         *out_value = p->values_[e][i];
         ok = true;
      }
   }
   LeaveCriticalSection(&p->cs_);
   return ok;
}

bool CLAP_ABI Plugin::params_value_to_text(const clap_plugin_t *plugin, clap_id param_id,
                                           double value, char *out_buffer,
                                           uint32_t out_buffer_capacity) {
   if (!plugin || !out_buffer || out_buffer_capacity == 0)
      return false;
   out_buffer[0] = '\0';
   if (param_id == kEngineParamId) {
      Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
      int idx = static_cast<int>(p->clamp_param(param_id, value));
      const EngineDef *ed = engine_def(idx);
      std::snprintf(out_buffer, out_buffer_capacity, "%d = %s", idx, ed ? ed->name : "");
      return true;
   }
   int e = -1, i = -1;
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   if (!p->find_param_slot(param_id, &e, &i))
      return false;
   const ParamDef *pd = param_def(e, i);
   format_param_value(*pd, clamp_param_value(*pd, value), out_buffer, out_buffer_capacity);
   return true;
}

bool CLAP_ABI Plugin::params_text_to_value(const clap_plugin_t *plugin, clap_id param_id,
                                           const char *param_value_text, double *out_value) {
   if (!plugin || !param_value_text || !out_value)
      return false;
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   std::string text = trim(param_value_text);
   if (text.empty())
      return false;

   if (param_id == kEngineParamId) {
      int idx = engine_index_from_name(text);
      if (idx >= 0) {
         *out_value = static_cast<double>(idx);
         return true;
      }
      for (int e = 0; e < ENGINE_COUNT; ++e) {
         const EngineDef *ed = engine_def(e);
         if (ed && engine_available(e) &&
             (iequals(text, ed->name) || iequals(text, ed->short_name))) {
            *out_value = static_cast<double>(e);
            return true;
         }
      }
      char *end = nullptr;
      double v = std::strtod(text.c_str(), &end);
      if (end && end != text.c_str()) {
         *out_value = p->clamp_param(param_id, v);
         return true;
      }
      return false;
   }

   int e = -1, i = -1;
   if (!p->find_param_slot(param_id, &e, &i))
      return false;
   const ParamDef *pd = param_def(e, i);
   if (pd->kind == PARAM_BOOL) {
      if (iequals(text, "on") || iequals(text, "true") || iequals(text, "yes")) {
         *out_value = 1.0;
         return true;
      }
      if (iequals(text, "off") || iequals(text, "false") || iequals(text, "no")) {
         *out_value = 0.0;
         return true;
      }
   }
   if (pd->kind == PARAM_CHOICE) {
      if (pd->choice_texts) {
         for (int c = 0; c < pd->choice_count; ++c) {
            if (pd->choice_texts[c] && iequals(text, pd->choice_texts[c])) {
               *out_value = static_cast<double>(c);
               return true;
            }
         }
      }
      char *end = nullptr;
      double v = std::strtod(text.c_str(), &end);
      if (!end || end == text.c_str())
         return false;
      /* Numeric text first matches an engine property value (this also makes
         the "prop = text" output of value_to_text round-trip), otherwise it is
         interpreted as a choice index. */
      if (pd->choice_values) {
         for (int c = 0; c < pd->choice_count; ++c) {
            if (std::fabs(v - static_cast<double>(pd->choice_values[c])) < 0.5) {
               *out_value = static_cast<double>(c);
               return true;
            }
         }
      }
      *out_value = clamp_param_value(*pd, v);
      return true;
   }
   char *end = nullptr;
   double v = std::strtod(text.c_str(), &end);
   if (!end || end == text.c_str())
      return false;
   *out_value = clamp_param_value(*pd, v);
   return true;
}

void CLAP_ABI Plugin::params_flush(const clap_plugin_t *plugin, const clap_input_events_t *in,
                                   const clap_output_events_t *out) {
   if (!plugin)
      return;
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   bool need_callback = false;
   EnterCriticalSection(&p->cs_);
   const bool defer_engine = p->active_;
   if (in && in->size && in->get) {
      const uint32_t count = in->size(in);
      for (uint32_t i = 0; i < count; ++i) {
         const clap_event_header_t *ev = in->get(in, i);
         p->handle_event_locked(ev, defer_engine, &need_callback);
      }
   }
   p->emit_pending_locked(out, 0);
   LeaveCriticalSection(&p->cs_);
   if (need_callback && p->host_ && p->host_->request_callback)
      p->host_->request_callback(p->host_);
   if (!defer_engine)
      p->refresh_gui();
}

/* ------------------------------------------------------------------ */
/* Audio ports extension                                              */
/* ------------------------------------------------------------------ */

uint32_t CLAP_ABI Plugin::audio_ports_count(const clap_plugin_t *plugin, bool is_input) {
   (void)plugin;
   (void)is_input;
   return 1;
}

bool CLAP_ABI Plugin::audio_ports_get(const clap_plugin_t *plugin, uint32_t index, bool is_input,
                                      clap_audio_port_info_t *info) {
   (void)plugin;
   if (!info || index != 0)
      return false;
   std::memset(info, 0, sizeof(*info));
   info->id = 0;
   info->flags = CLAP_AUDIO_PORT_IS_MAIN;
   info->channel_count = 2;
   info->port_type = CLAP_PORT_STEREO;
   info->in_place_pair = 0;
   std::snprintf(info->name, sizeof(info->name), "%s", is_input ? "Input (stereo)" : "Output (stereo)");
   return true;
}

/* ------------------------------------------------------------------ */
/* State extension                                                    */
/* ------------------------------------------------------------------ */

bool CLAP_ABI Plugin::state_save(const clap_plugin_t *plugin, const clap_ostream_t *stream) {
   if (!plugin || !stream || !stream->write)
      return false;
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);

   int engine = 0;
   double values[ENGINE_COUNT][kMaxEngineParams];
   int modes[ENGINE_COUNT];
   std::wstring paths[ENGINE_COUNT];
   EnterCriticalSection(&p->cs_);
   engine = p->engine_;
   std::memcpy(values, p->values_, sizeof(values));
   for (int e = 0; e < ENGINE_COUNT; ++e) {
      modes[e] = p->config_mode_[e];
      paths[e] = p->config_path_[e];
   }
   LeaveCriticalSection(&p->cs_);

   std::string text;
   text.reserve(4096);
   char line[256];
   text += kStateMagic;
   text += "\n";
   std::snprintf(line, sizeof(line), "engine=%d\n", engine);
   text += line;
   for (int e = 0; e < ENGINE_COUNT; ++e) {
      std::snprintf(line, sizeof(line), "config.%d.mode=%s\n", e, mode_name(modes[e]));
      text += line;
      std::string hex = hex_encode(wide_to_utf8(paths[e]));
      std::snprintf(line, sizeof(line), "config.%d.path_hex=", e);
      text += line;
      text += hex;
      text += "\n";
   }
   std::snprintf(line, sizeof(line), "param.%u=%.9g\n", static_cast<unsigned>(kEngineParamId),
                 static_cast<double>(engine));
   text += line;
   for (int e = 0; e < ENGINE_COUNT; ++e) {
      const EngineDef *ed = engine_def(e);
      for (int i = 0; i < ed->param_count; ++i) {
         std::snprintf(line, sizeof(line), "param.%u=%.9g\n",
                       static_cast<unsigned>(param_id(e, i)), values[e][i]);
         text += line;
      }
   }

   size_t pos = 0;
   while (pos < text.size()) {
      const int64_t n = stream->write(stream, text.data() + pos,
                                      static_cast<uint64_t>(text.size() - pos));
      if (n <= 0)
         return false;
      pos += static_cast<size_t>(n);
   }
   return true;
}

bool CLAP_ABI Plugin::state_load(const clap_plugin_t *plugin, const clap_istream_t *stream) {
   if (!plugin || !stream || !stream->read)
      return false;
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);

   std::string text;
   char buf[4096];
   for (;;) {
      const int64_t n = stream->read(stream, buf, sizeof(buf));
      if (n < 0)
         return false;
      if (n == 0)
         break;
      if (text.size() + static_cast<size_t>(n) > 16u * 1024u * 1024u)
         return false;
      text.append(buf, static_cast<size_t>(n));
   }
   if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
       static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF)
      text.erase(0, 3);

   size_t first_nl = text.find('\n');
   std::string first = trim(first_nl == std::string::npos ? text : text.substr(0, first_nl));
   if (first != kStateMagic && first != kLegacyStateMagic)
      return false;

   double tmp_values[ENGINE_COUNT][kMaxEngineParams];
   int tmp_modes[ENGINE_COUNT];
   std::wstring tmp_paths[ENGINE_COUNT];
   for (int e = 0; e < ENGINE_COUNT; ++e) {
      tmp_modes[e] = LOAD_AUTO;
      for (int i = 0; i < kMaxEngineParams; ++i) {
         const ParamDef *pd = param_def(e, i);
         tmp_values[e][i] = pd ? default_param_value(*pd) : 0.0;
      }
   }
   int tmp_engine = 0;
   double tmp_engine_value = 0.0;

   size_t pos = (first_nl == std::string::npos) ? text.size() : first_nl + 1;
   while (pos < text.size()) {
      size_t nl = text.find('\n', pos);
      std::string line = trim((nl == std::string::npos) ? text.substr(pos) : text.substr(pos, nl - pos));
      if (!line.empty() && line[0] != '#') {
         size_t eq = line.find('=');
         if (eq != std::string::npos) {
            std::string key = trim(line.substr(0, eq));
            std::string val = trim(line.substr(eq + 1));
            if (key == "engine") {
               int e = 0;
               if (parse_int_strict(val, &e) && e >= 0 && e < ENGINE_COUNT) {
                  if (!engine_available(e))
                     e = ENGINE_WOWHD;
                  tmp_engine = e;
                  tmp_engine_value = static_cast<double>(e);
               }
            } else if (key.compare(0, 7, "config.") == 0 && key.size() >= 13) {
               char ec = key[7];
               if (ec >= '0' && ec <= '4') {
                  int e = ec - '0';
                  if (key.compare(9, std::string::npos, "mode") == 0) {
                     int m = LOAD_AUTO;
                     if (parse_mode(val, &m))
                        tmp_modes[e] = m;
                  } else if (key.compare(9, std::string::npos, "path_hex") == 0) {
                     std::string bytes;
                     if (hex_decode(val, &bytes))
                        tmp_paths[e] = utf8_to_wide(bytes);
                  }
               }
            } else if (key.compare(0, 6, "param.") == 0) {
               std::string ids = key.substr(6);
               if (ids.empty())
                  return false;
               char *end = nullptr;
               unsigned long raw_id = std::strtoul(ids.c_str(), &end, 10);
               if (!end || *end != '\0')
                  return false;
               clap_id id = static_cast<clap_id>(raw_id);
               char *v_end = nullptr;
               double v = std::strtod(val.c_str(), &v_end);
               if (!v_end || v_end == val.c_str() || *v_end || !std::isfinite(v))
                  return false;
               if (id == kEngineParamId) {
                  int e = static_cast<int>(p->clamp_param(id, v));
                  if (e < 0)
                     e = 0;
                  if (e >= ENGINE_COUNT)
                     e = ENGINE_COUNT - 1;
                  tmp_engine = e;
                  tmp_engine_value = static_cast<double>(e);
               } else {
                  int e = -1, i = -1;
                  if (p->find_param_slot(id, &e, &i)) {
                     const ParamDef *pd = param_def(e, i);
                     tmp_values[e][i] = clamp_param_value(*pd, v);
                  }
               }
            }
         }
      }
      if (nl == std::string::npos)
         break;
      pos = nl + 1;
   }

   EnterCriticalSection(&p->cs_);
   std::memcpy(p->values_, tmp_values, sizeof(tmp_values));
   for (int e = 0; e < ENGINE_COUNT; ++e) {
      p->config_mode_[e] = tmp_modes[e];
      p->config_path_[e] = tmp_paths[e];
   }
   p->engine_ = tmp_engine;
   p->engine_value_ = tmp_engine_value;
   p->pending_reload_ = false;
   p->pending_engine_switch_ = false;
   p->pending_notify_engine_ = false;
   std::memset(p->pending_values_, 0, sizeof(p->pending_values_));
   p->reload_engine_locked();
   LeaveCriticalSection(&p->cs_);
   if (p->host_params_ && p->host_params_->rescan)
      p->host_params_->rescan(p->host_, CLAP_PARAM_RESCAN_VALUES);
   p->refresh_gui();
   return true;
}

/* ------------------------------------------------------------------ */
/* GUI extension                                                      */
/* ------------------------------------------------------------------ */

bool CLAP_ABI Plugin::gui_is_api_supported(const clap_plugin_t *plugin, const char *api,
                                           bool is_floating) {
   (void)plugin;
   return gui_is_api_supported_win32(api, is_floating);
}

bool CLAP_ABI Plugin::gui_get_preferred_api(const clap_plugin_t *plugin, const char **api,
                                            bool *is_floating) {
   (void)plugin;
   if (!api || !is_floating)
      return false;
   *api = CLAP_WINDOW_API_WIN32;
   *is_floating = false;
   return true;
}

bool CLAP_ABI Plugin::gui_create(const clap_plugin_t *plugin, const char *api,
                                 bool is_floating) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   if (!p || p->gui_)
      return p && p->gui_ != nullptr;
   if (!gui_is_api_supported_win32(api, is_floating))
      return false;
   p->gui_floating_ = is_floating;
   p->gui_ = gui_create_win32(p, is_floating, p->gui_scale_);
   return p->gui_ != nullptr;
}

void CLAP_ABI Plugin::gui_destroy(const clap_plugin_t *plugin) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   if (!p || !p->gui_)
      return;
   gui_destroy_win32(p->gui_);
   p->gui_ = nullptr;
}

bool CLAP_ABI Plugin::gui_set_scale(const clap_plugin_t *plugin, double scale) {
   Plugin *p = static_cast<Plugin *>(plugin ? plugin->plugin_data : nullptr);
   if (!p || !(scale > 0.0) || !std::isfinite(scale))
      return false;
   p->gui_scale_ = scale;
   if (p->gui_)
      return gui_set_scale_win32(p->gui_, scale);
   return true;
}

bool CLAP_ABI Plugin::gui_get_size(const clap_plugin_t *plugin, uint32_t *width,
                                   uint32_t *height) {
   Plugin *p = static_cast<Plugin *>(plugin ? plugin->plugin_data : nullptr);
   if (!p || !p->gui_ || !width || !height)
      return false;
   return gui_get_size_win32(p->gui_, width, height);
}

bool CLAP_ABI Plugin::gui_can_resize(const clap_plugin_t *plugin) {
   (void)plugin;
   return false;
}

bool CLAP_ABI Plugin::gui_get_resize_hints(const clap_plugin_t *plugin,
                                           clap_gui_resize_hints_t *hints) {
   (void)plugin;
   (void)hints;
   return false;
}

bool CLAP_ABI Plugin::gui_adjust_size(const clap_plugin_t *plugin, uint32_t *width,
                                      uint32_t *height) {
   (void)plugin;
   (void)width;
   (void)height;
   return false;
}

bool CLAP_ABI Plugin::gui_set_size(const clap_plugin_t *plugin, uint32_t width,
                                   uint32_t height) {
   (void)plugin;
   (void)width;
   (void)height;
   return false;
}

bool CLAP_ABI Plugin::gui_set_parent(const clap_plugin_t *plugin, const clap_window_t *window) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   if (!p || !p->gui_ || !window || p->gui_floating_)
      return false;
   if (!window->api || std::strcmp(window->api, CLAP_WINDOW_API_WIN32) != 0)
      return false;
   return gui_set_parent_win32(p->gui_, window->win32);
}

bool CLAP_ABI Plugin::gui_set_transient(const clap_plugin_t *plugin,
                                        const clap_window_t *window) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   if (!p || !p->gui_ || !window || !p->gui_floating_)
      return false;
   if (!window->api || std::strcmp(window->api, CLAP_WINDOW_API_WIN32) != 0)
      return false;
   return gui_set_transient_win32(p->gui_, window->win32);
}

void CLAP_ABI Plugin::gui_suggest_title(const clap_plugin_t *plugin, const char *title) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   if (p && p->gui_)
      gui_suggest_title_win32(p->gui_, title ? title : kPluginName);
}

bool CLAP_ABI Plugin::gui_show(const clap_plugin_t *plugin) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   if (!p || !p->gui_)
      return false;
   return gui_show_win32(p->gui_, true);
}

bool CLAP_ABI Plugin::gui_hide(const clap_plugin_t *plugin) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   if (!p || !p->gui_)
      return false;
   return gui_show_win32(p->gui_, false);
}

/* ------------------------------------------------------------------ */
/* Metadata extension                                                 */
/* ------------------------------------------------------------------ */

const srs_engine_meta_t *CLAP_ABI Plugin::meta_get_engine(const clap_plugin_t *plugin,
                                                           uint32_t index) {
   (void)plugin;
   return meta_engine(index);
}

const srs_param_meta_t *CLAP_ABI Plugin::meta_get_param(const clap_plugin_t *plugin,
                                                         uint32_t engine, uint32_t index) {
   (void)plugin;
   return meta_param(engine, index);
}

const char *CLAP_ABI Plugin::meta_get_loading_status(const clap_plugin_t *plugin) {
   Plugin *p = static_cast<Plugin *>(plugin->plugin_data);
   static thread_local std::string tls;
   if (!p) {
      tls.clear();
      return tls.c_str();
   }
   EnterCriticalSection(&p->cs_);
   tls = p->status_;
   LeaveCriticalSection(&p->cs_);
   return tls.c_str();
}

/* ------------------------------------------------------------------ */
/* GUI-facing state API                                               */
/* ------------------------------------------------------------------ */

int Plugin::gui_current_engine() {
   EnterCriticalSection(&cs_);
   int e = engine_;
   LeaveCriticalSection(&cs_);
   return e;
}

int Plugin::gui_config_mode(int engine_index) {
   if (engine_index < 0 || engine_index >= ENGINE_COUNT)
      return LOAD_AUTO;
   EnterCriticalSection(&cs_);
   int m = config_mode_[engine_index];
   LeaveCriticalSection(&cs_);
   return m;
}

std::wstring Plugin::gui_config_path(int engine_index) {
   if (engine_index < 0 || engine_index >= ENGINE_COUNT)
      return std::wstring();
   EnterCriticalSection(&cs_);
   std::wstring p = config_path_[engine_index];
   LeaveCriticalSection(&cs_);
   return p;
}

void Plugin::gui_select_engine(int engine_index) {
   if (engine_index < 0 || engine_index >= ENGINE_COUNT || !engine_available(engine_index))
      return;
   bool notify = false;
   EnterCriticalSection(&cs_);
   if (engine_index != engine_) {
      engine_ = engine_index;
      engine_value_ = static_cast<double>(engine_index);
      pending_reload_ = false;
      pending_engine_switch_ = false;
      reload_engine_locked();
      pending_notify_engine_ = true;
      notify = true;
   }
   LeaveCriticalSection(&cs_);
   if (notify)
      request_flush();
   refresh_gui();
}

void Plugin::gui_set_value(clap_id id, double value) {
   EnterCriticalSection(&cs_);
   set_param_locked(id, value, true);
   LeaveCriticalSection(&cs_);
   request_flush();
}

void Plugin::gui_apply_config(int engine_index, int mode, const std::wstring &path) {
   if (engine_index < 0 || engine_index >= ENGINE_COUNT || !engine_available(engine_index))
      return;
   if (mode < LOAD_AUTO || mode > LOAD_COM)
      mode = LOAD_AUTO;
   EnterCriticalSection(&cs_);
   config_mode_[engine_index] = mode;
   config_path_[engine_index] = path;
   if (mode != LOAD_COM)
      approved_path_[engine_index] = path;
   if (engine_index == engine_)
      reload_engine_locked();
   LeaveCriticalSection(&cs_);
   if (host_ && host_->get_extension) {
      auto *state = static_cast<const clap_host_state_t *>(host_->get_extension(host_, CLAP_EXT_STATE));
      if (state && state->mark_dirty)
         state->mark_dirty(host_);
   }
   refresh_gui();
}

std::string Plugin::gui_status_text() {
   EnterCriticalSection(&cs_);
   std::string s = status_;
   LeaveCriticalSection(&cs_);
   return s;
}

} // namespace srs

/* ------------------------------------------------------------------ */
/* CLAP entry point and plugin factory                                */
/* ------------------------------------------------------------------ */

namespace {

uint32_t CLAP_ABI factory_get_plugin_count(const clap_plugin_factory_t *factory) {
   (void)factory;
   return 1;
}

const clap_plugin_descriptor_t *CLAP_ABI
factory_get_plugin_descriptor(const clap_plugin_factory_t *factory, uint32_t index) {
   (void)factory;
   if (index != 0)
      return nullptr;
   return &srs::kDescriptor;
}

const clap_plugin_t *CLAP_ABI factory_create_plugin(const clap_plugin_factory_t *factory,
                                                    const clap_host_t *host,
                                                    const char *plugin_id) {
   (void)factory;
   if (!plugin_id || std::strcmp(plugin_id, srs::kPluginId) != 0)
      return nullptr;
   srs::Plugin *p = new srs::Plugin();
   p->set_host(host);
   return p->clap_plugin();
}

const clap_plugin_factory_t kPluginFactory = {
    factory_get_plugin_count,
    factory_get_plugin_descriptor,
    factory_create_plugin};

LONG g_entry_init_count = 0;

bool CLAP_ABI entry_init(const char *plugin_path) {
   LONG n = InterlockedIncrement(&g_entry_init_count);
   if (n == 1)
      srs::engine_tables_init();
   (void)plugin_path;
   return true;
}

void CLAP_ABI entry_deinit(void) {
   if (!InterlockedDecrement(&g_entry_init_count))
      srs::gui_shutdown_win32();
}

const void *CLAP_ABI entry_get_factory(const char *factory_id) {
   if (factory_id && std::strcmp(factory_id, CLAP_PLUGIN_FACTORY_ID) == 0)
      return &kPluginFactory;
   return nullptr;
}

} // namespace

extern "C" {

CLAP_EXPORT const clap_plugin_entry_t clap_entry = {
    CLAP_VERSION_INIT,
    entry_init,
    entry_deinit,
    entry_get_factory};

} // extern "C"
