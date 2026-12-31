/*
 * clap_probe.exe - test host for SRSWOW Wrapper.
 *
 * Commands:
 *   --plugin <path> --list
 *   --plugin <path> --process --in <wav> --out <wav> [--engine N|name]
 *            [--rate N] [--block N] [--set name=value]...
 *            [--mode auto|path|com] [--path <dll>] [--state-in file]
 *            [--state-out file] [--switch-at <frame> --switch-engine N]
 *            [--in-place]
 *   --plugin <path> --selftest [--in <wav>]
 *   --plugin <path> --gui-test
 *   --plugin <path> --status
 */
#include <windows.h>
#include <commctrl.h>

#include <clap/clap.h>
#include <clap/entry.h>
#include <clap/ext/audio-ports.h>
#include <clap/ext/gui.h>
#include <clap/ext/log.h>
#include <clap/ext/params.h>
#include <clap/ext/state.h>
#include <clap/factory/plugin-factory.h>

#include "engine_tables.h"
#include "srs_metadata.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace srs;

static int g_failures = 0;
static bool g_verbose = false;

static void check(bool cond, const char *fmt, ...) {
   if (!cond) {
      ++g_failures;
      std::fprintf(stderr, "FAIL: ");
   } else {
      std::fprintf(stderr, "ok:   ");
   }
   va_list ap;
   va_start(ap, fmt);
   std::vfprintf(stderr, fmt, ap);
   va_end(ap);
   std::fprintf(stderr, "\n");
}

static HWND find_child_class(HWND parent, const wchar_t *cls) {
   HWND child = nullptr;
   while ((child = FindWindowExW(parent, child, nullptr, nullptr)) != nullptr) {
      wchar_t name[80] = {};
      GetClassNameW(child, name, 80);
      if (std::wcscmp(name, cls) == 0)
         return child;
      HWND deeper = find_child_class(child, cls);
      if (deeper)
         return deeper;
   }
   return nullptr;
}

static HWND find_control_id(HWND parent, int id) {
   HWND child = nullptr;
   while ((child = FindWindowExW(parent, child, nullptr, nullptr)) != nullptr) {
      if (GetDlgCtrlID(child) == id)
         return child;
      HWND deeper = find_control_id(child, id);
      if (deeper)
         return deeper;
   }
   return nullptr;
}

static std::wstring control_class(HWND hwnd) {
   wchar_t buf[80] = {};
   if (!hwnd || !GetClassNameW(hwnd, buf, 80))
      return std::wstring();
   return std::wstring(buf);
}

static std::wstring control_text(HWND hwnd) {
   if (!hwnd)
      return std::wstring();
   int n = GetWindowTextLengthW(hwnd);
   if (n <= 0)
      return std::wstring();
   std::vector<wchar_t> buf(static_cast<size_t>(n) + 1, L'\0');
   GetWindowTextW(hwnd, buf.data(), n + 1);
   return std::wstring(buf.data(), static_cast<size_t>(n));
}

struct TipFind {
   HWND panel;
   HWND found;
};

/* Identify the plugin's tooltip by the tool windows it holds rather than by
 * GW_OWNER: on native Windows the owner becomes the desktop when the editor
 * is first created as a hidden child of GetDesktopWindow(). */
static BOOL CALLBACK find_tooltip_proc(HWND hwnd, LPARAM lp) {
   TipFind *f = reinterpret_cast<TipFind *>(lp);
   if (control_class(hwnd) != L"tooltips_class32")
      return TRUE;
   int count = static_cast<int>(SendMessageW(hwnd, TTM_GETTOOLCOUNT, 0, 0));
   for (int i = 0; i < count; ++i) {
      TOOLINFOW ti;
      std::memset(&ti, 0, sizeof(ti));
      ti.cbSize = TTTOOLINFOW_V2_SIZE;
      if (SendMessageW(hwnd, TTM_ENUMTOOLSW, static_cast<WPARAM>(i),
                       reinterpret_cast<LPARAM>(&ti)) &&
          ti.hwnd == f->panel) {
         f->found = hwnd;
         return FALSE;
      }
   }
   return TRUE;
}

static HWND find_plugin_tooltip(HWND panel) {
   TipFind f{panel, nullptr};
   EnumThreadWindows(GetCurrentThreadId(), &find_tooltip_proc, reinterpret_cast<LPARAM>(&f));
   return f.found;
}

/* ------------------------------------------------------------------ */
/* Host implementation                                                */
/* ------------------------------------------------------------------ */

struct HostCtx {
   int callback_requests;
   int process_requests;
   int flush_requests;
   int restart_requests;
   int closed_calls;
   int last_closed_was_destroyed;
   int log_errors;
   int log_infos;
   bool callback_pending;
   bool quiet;
};

static HostCtx *ctx_of(const clap_host_t *host) {
   return static_cast<HostCtx *>(host->host_data);
}

static void CLAP_ABI host_log(const clap_host_t *host, clap_log_severity sev, const char *msg) {
   HostCtx *c = ctx_of(host);
   if (sev >= CLAP_LOG_ERROR)
      ++c->log_errors;
   else
      ++c->log_infos;
   if (!c->quiet || sev >= CLAP_LOG_WARNING) {
      static const char *names[] = {"DEBUG", "INFO", "WARN", "ERROR", "FATAL", "HOST", "PLUGIN"};
      const char *n = (sev >= 0 && sev <= 6) ? names[sev] : "?";
      std::fprintf(stderr, "[plugin log %s] %s\n", n, msg ? msg : "");
   }
}

static const clap_host_log_t kHostLog = {host_log};

static void CLAP_ABI host_params_rescan(const clap_host_t *, clap_param_rescan_flags) {}
static void CLAP_ABI host_params_clear(const clap_host_t *, clap_id, clap_param_clear_flags) {}
static void CLAP_ABI host_params_request_flush(const clap_host_t *host) {
   ++ctx_of(host)->flush_requests;
}
static const clap_host_params_t kHostParams = {host_params_rescan, host_params_clear,
                                               host_params_request_flush};

static void CLAP_ABI host_gui_resize_hints_changed(const clap_host_t *) {}
static bool CLAP_ABI host_gui_request_resize(const clap_host_t *, uint32_t, uint32_t) {
   return false;
}
static bool CLAP_ABI host_gui_request_show(const clap_host_t *) { return false; }
static bool CLAP_ABI host_gui_request_hide(const clap_host_t *) { return false; }
static void CLAP_ABI host_gui_closed(const clap_host_t *host, bool was_destroyed) {
   ++ctx_of(host)->closed_calls;
   ctx_of(host)->last_closed_was_destroyed = was_destroyed ? 1 : 0;
}
static const clap_host_gui_t kHostGui = {host_gui_resize_hints_changed, host_gui_request_resize,
                                         host_gui_request_show, host_gui_request_hide,
                                         host_gui_closed};

static const void *CLAP_ABI host_get_extension(const clap_host_t *host, const char *id) {
   (void)host;
   if (std::strcmp(id, CLAP_EXT_LOG) == 0)
      return &kHostLog;
   if (std::strcmp(id, CLAP_EXT_PARAMS) == 0)
      return &kHostParams;
   if (std::strcmp(id, CLAP_EXT_GUI) == 0)
      return &kHostGui;
   return nullptr;
}

static void CLAP_ABI host_request_restart(const clap_host_t *host) {
   ++ctx_of(host)->restart_requests;
}
static void CLAP_ABI host_request_process(const clap_host_t *host) {
   ++ctx_of(host)->process_requests;
}
static void CLAP_ABI host_request_callback(const clap_host_t *host) {
   HostCtx *c = ctx_of(host);
   ++c->callback_requests;
   c->callback_pending = true;
}

/* ------------------------------------------------------------------ */
/* Event lists                                                        */
/* ------------------------------------------------------------------ */

struct EventList {
   std::vector<clap_event_param_value_t> values;
   std::vector<clap_event_param_gesture_t> gestures;
   std::vector<clap_event_header_t> headers; /* copies for get() */
};

static uint32_t CLAP_ABI events_size(const clap_input_events_t *list) {
   const EventList *e = static_cast<const EventList *>(list->ctx);
   return static_cast<uint32_t>(e->headers.size());
}
static const clap_event_header_t *CLAP_ABI events_get(const clap_input_events_t *list,
                                                      uint32_t index) {
   const EventList *e = static_cast<const EventList *>(list->ctx);
   return index < e->headers.size() ? &e->headers[index] : nullptr;
}
static bool CLAP_ABI out_events_push(const clap_output_events_t *list,
                                     const clap_event_header_t *event) {
   (void)list;
   (void)event;
   return true;
}

struct SimpleEvents {
   EventList list;
   clap_input_events_t in;
   clap_output_events_t out;
};

static void simple_events_init(SimpleEvents *se) {
   se->in.ctx = &se->list;
   se->in.size = &events_size;
   se->in.get = &events_get;
   se->out.ctx = nullptr;
   se->out.try_push = &out_events_push;
}

static void add_param_event(EventList *el, clap_id id, double value) {
   clap_event_param_value_t ev;
   std::memset(&ev, 0, sizeof(ev));
   ev.header.size = sizeof(ev);
   ev.header.time = 0;
   ev.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
   ev.header.type = CLAP_EVENT_PARAM_VALUE;
   ev.param_id = id;
   ev.cookie = nullptr;
   ev.note_id = -1;
   ev.port_index = -1;
   ev.channel = -1;
   ev.key = -1;
   ev.value = value;
   el->values.push_back(ev);
   /* get() must return a pointer to the event header; keep a parallel header copy that is
      actually the value event's header (the structs are layout-compatible at the front). */
   el->headers.push_back(ev.header);
}

static const clap_event_header_t *get_fixed_event(const clap_input_events_t *list, uint32_t index) {
   /* Re-derive pointer from values/gestures storage so the full event is visible. */
   const EventList *e = static_cast<const EventList *>(list->ctx);
   if (index < e->values.size())
      return &e->values[index].header;
   index -= static_cast<uint32_t>(e->values.size());
   if (index < e->gestures.size())
      return &e->gestures[index].header;
   return nullptr;
}

static void simple_events_prepare(SimpleEvents *se) {
   se->list.headers.clear();
   for (size_t i = 0; i < se->list.values.size(); ++i)
      se->list.headers.push_back(se->list.values[i].header);
   se->in.get = &get_fixed_event;
}

/* ------------------------------------------------------------------ */
/* Plugin wrapper                                                     */
/* ------------------------------------------------------------------ */

struct LoadedPlugin {
   HMODULE mod;
   const clap_plugin_entry_t *entry;
   const clap_plugin_factory_t *factory;
   const clap_plugin_t *plugin;
   HostCtx ctx;
   const clap_plugin_params_t *params;
   const clap_plugin_audio_ports_t *ports;
   const clap_plugin_state_t *state;
   const clap_plugin_gui_t *gui;
   const srs_metadata_t *meta;
   clap_host_t host;
   SimpleEvents events;
};

static bool load_plugin(const char *path, LoadedPlugin *lp) {
   int wlen = MultiByteToWideChar(CP_UTF8, 0, path, -1, nullptr, 0);
   std::vector<wchar_t> wpath(static_cast<size_t>(wlen) + 1, L'\0');
   MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath.data(), wlen);
   lp->mod = LoadLibraryW(wpath.data());
   if (!lp->mod) {
      std::fprintf(stderr, "LoadLibrary(%s) failed: %lu\n", path, GetLastError());
      return false;
   }
   lp->entry = static_cast<const clap_plugin_entry_t *>(
       reinterpret_cast<void *>(GetProcAddress(lp->mod, "clap_entry")));
   if (!lp->entry) {
      std::fprintf(stderr, "clap_entry export not found\n");
      return false;
   }
   if (!lp->entry->init || !lp->entry->init(path)) {
      std::fprintf(stderr, "clap_entry.init failed\n");
      return false;
   }
   lp->factory = static_cast<const clap_plugin_factory_t *>(
       lp->entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
   if (!lp->factory) {
      std::fprintf(stderr, "plugin factory not found\n");
      return false;
   }
   lp->host.clap_version = CLAP_VERSION_INIT;
   lp->host.host_data = &lp->ctx;
   lp->host.name = "clap_probe";
   lp->host.vendor = "srswow-wrapper";
   lp->host.url = "";
   lp->host.version = "1.0";
   lp->host.get_extension = &host_get_extension;
   lp->host.request_restart = &host_request_restart;
   lp->host.request_process = &host_request_process;
   lp->host.request_callback = &host_request_callback;
   lp->ctx.quiet = true;
   simple_events_init(&lp->events);

   lp->plugin = lp->factory->create_plugin(lp->factory, &lp->host, "com.srswow.wrapper");
   if (!lp->plugin) {
      std::fprintf(stderr, "factory.create returned null\n");
      return false;
   }
   if (!lp->plugin->init(lp->plugin)) {
      std::fprintf(stderr, "plugin.init failed\n");
      return false;
   }
   lp->params = static_cast<const clap_plugin_params_t *>(
       lp->plugin->get_extension(lp->plugin, CLAP_EXT_PARAMS));
   lp->ports = static_cast<const clap_plugin_audio_ports_t *>(
       lp->plugin->get_extension(lp->plugin, CLAP_EXT_AUDIO_PORTS));
   lp->state = static_cast<const clap_plugin_state_t *>(
       lp->plugin->get_extension(lp->plugin, CLAP_EXT_STATE));
   lp->gui = static_cast<const clap_plugin_gui_t *>(
       lp->plugin->get_extension(lp->plugin, CLAP_EXT_GUI));
   lp->meta = static_cast<const srs_metadata_t *>(
       lp->plugin->get_extension(lp->plugin, SRS_CLAP_EXT_METADATA));
   return true;
}

static void unload_plugin(LoadedPlugin *lp) {
   if (lp->plugin) {
      lp->plugin->destroy(lp->plugin);
      lp->plugin = nullptr;
   }
   if (lp->entry) {
      lp->entry->deinit();
      lp->entry = nullptr;
   }
   if (lp->mod) {
      FreeLibrary(lp->mod);
      lp->mod = nullptr;
   }
}

static void pump_callbacks(LoadedPlugin *lp) {
   int guard = 0;
   while (lp->ctx.callback_pending && guard++ < 16) {
      lp->ctx.callback_pending = false;
      lp->plugin->on_main_thread(lp->plugin);
   }
}

static void flush_param_events(LoadedPlugin *lp) {
   simple_events_prepare(&lp->events);
   lp->params->flush(lp->plugin, &lp->events.in, &lp->events.out);
   lp->events.list.values.clear();
   lp->events.list.gestures.clear();
   lp->events.list.headers.clear();
}

static bool param_id_by_name(LoadedPlugin *lp, int engine, const std::string &name, clap_id *out) {
   char *end = nullptr;
   unsigned long numeric = std::strtoul(name.c_str(), &end, 10);
   if (end && *end == '\0' && end != name.c_str()) {
      *out = static_cast<clap_id>(numeric);
      return true;
   }
   if (lp->meta && lp->meta->get_param) {
      for (uint32_t e = 0; e < lp->meta->engine_count; ++e) {
         if (engine >= 0 && e != static_cast<uint32_t>(engine))
            continue;
         const srs_engine_meta_t *em = lp->meta->get_engine(lp->plugin, e);
         if (!em)
            continue;
         for (uint32_t i = 0; i < em->param_count; ++i) {
            const srs_param_meta_t *pm = lp->meta->get_param(lp->plugin, e, i);
            if (!pm)
               continue;
            if (name == pm->clap_name || name == pm->display_name) {
               *out = pm->id;
               return true;
            }
         }
      }
   }
   return false;
}

static int engine_index_from_arg(const char *s) {
   if (!s)
      return -1;
   char *end = nullptr;
   long v = std::strtol(s, &end, 10);
   if (end && *end == '\0' && end != s) {
      if (v >= 0 && v < ENGINE_COUNT && engine_available(static_cast<int>(v)))
         return static_cast<int>(v);
      return -1;
   }
   for (int e = 0; e < ENGINE_COUNT; ++e) {
      const EngineDef *ed = engine_def(e);
      if (ed && engine_available(e) &&
          (_stricmp(s, ed->id) == 0 || _stricmp(s, ed->short_name) == 0 ||
           _stricmp(s, ed->name) == 0))
         return e;
   }
   return -1;
}

/* ------------------------------------------------------------------ */
/* WAV I/O                                                            */
/* ------------------------------------------------------------------ */

struct WavData {
   int sample_rate;
   int channels;
   std::vector<float> samples; /* interleaved */
   int frames() const { return channels > 0 ? static_cast<int>(samples.size() / channels) : 0; }
};

static uint16_t rd16(const unsigned char *p) {
   return static_cast<uint16_t>(p[0] | (p[1] << 8));
}
static uint32_t rd32(const unsigned char *p) {
   return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
          (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

static bool read_wav(const char *path, WavData *out) {
   FILE *f = std::fopen(path, "rb");
   if (!f) {
      std::fprintf(stderr, "cannot open %s\n", path);
      return false;
   }
   std::fseek(f, 0, SEEK_END);
   long len = std::ftell(f);
   std::fseek(f, 0, SEEK_SET);
   std::vector<unsigned char> b(static_cast<size_t>(len > 0 ? len : 0));
   if (len > 0 && std::fread(b.data(), 1, b.size(), f) != b.size()) {
      std::fclose(f);
      return false;
   }
   std::fclose(f);
   if (b.size() < 12 || std::memcmp(b.data(), "RIFF", 4) != 0 ||
       std::memcmp(b.data() + 8, "WAVE", 4) != 0) {
      std::fprintf(stderr, "%s is not a RIFF/WAVE file\n", path);
      return false;
   }
   int fmt = 0, channels = 0, rate = 0, bits = 0;
   long data_off = -1, data_len = 0;
   size_t p = 12;
   while (p + 8 <= b.size()) {
      const unsigned char *ch = b.data() + p;
      uint32_t size = rd32(ch + 4);
      size_t body = p + 8;
      if (std::memcmp(ch, "fmt ", 4) == 0 && body + 16 <= b.size()) {
         fmt = rd16(b.data() + body);
         channels = rd16(b.data() + body + 2);
         rate = static_cast<int>(rd32(b.data() + body + 4));
         bits = rd16(b.data() + body + 14);
         if (fmt == 0xFFFE && body + 26 <= b.size())
            fmt = rd16(b.data() + body + 24);
      } else if (std::memcmp(ch, "data", 4) == 0) {
         data_off = static_cast<long>(body);
         data_len = static_cast<long>(size);
         if (body + size > b.size())
            data_len = static_cast<long>(b.size() - body);
      }
      p = body + size + (size & 1);
   }
   if (data_off < 0 || channels < 1 || rate < 1) {
      std::fprintf(stderr, "%s: missing fmt/data chunk\n", path);
      return false;
   }
   if (fmt != 1 && fmt != 3) {
      std::fprintf(stderr, "%s: unsupported WAV format %d\n", path, fmt);
      return false;
   }
   int bytes_per = bits / 8;
   if (bytes_per <= 0) {
      std::fprintf(stderr, "%s: invalid bits %d\n", path, bits);
      return false;
   }
   int frame_bytes = bytes_per * channels;
   int frames = static_cast<int>(data_len / frame_bytes);
   out->sample_rate = rate;
   out->channels = channels;
   out->samples.resize(static_cast<size_t>(frames) * channels);
   bool is_float = (fmt == 3);
   for (int i = 0; i < frames * channels; ++i) {
      const unsigned char *q = b.data() + data_off + static_cast<long>(i) * bytes_per;
      float v = 0.0f;
      if (bits == 8) {
         v = (static_cast<int>(q[0]) - 128) / 128.0f;
      } else if (bits == 16) {
         int16_t s = static_cast<int16_t>(rd16(q));
         v = s / 32768.0f;
      } else if (bits == 24) {
         int32_t s = static_cast<int32_t>(q[0] | (q[1] << 8) | (q[2] << 16));
         if (s & 0x800000)
            s |= ~0xFFFFFF;
         v = s / 8388608.0f;
      } else if (bits == 32) {
         if (is_float) {
            uint32_t u = rd32(q);
            std::memcpy(&v, &u, 4);
         } else {
            int32_t s = static_cast<int32_t>(rd32(q));
            v = static_cast<float>(s / 2147483648.0);
         }
      } else {
         std::fprintf(stderr, "%s: unsupported bits %d\n", path, bits);
         return false;
      }
      out->samples[static_cast<size_t>(i)] = v;
   }
   return true;
}

static void wr16(FILE *f, uint16_t v) {
   unsigned char b[2] = {static_cast<unsigned char>(v & 0xff),
                         static_cast<unsigned char>((v >> 8) & 0xff)};
   std::fwrite(b, 1, 2, f);
}
static void wr32(FILE *f, uint32_t v) {
   unsigned char b[4] = {static_cast<unsigned char>(v & 0xff),
                         static_cast<unsigned char>((v >> 8) & 0xff),
                         static_cast<unsigned char>((v >> 16) & 0xff),
                         static_cast<unsigned char>((v >> 24) & 0xff)};
   std::fwrite(b, 1, 4, f);
}

static bool write_wav_float(const char *path, int rate, int channels,
                            const std::vector<float> &samples) {
   FILE *f = std::fopen(path, "wb");
   if (!f) {
      std::fprintf(stderr, "cannot create %s\n", path);
      return false;
   }
   uint32_t data_len = static_cast<uint32_t>(samples.size() * sizeof(float));
   std::fwrite("RIFF", 1, 4, f);
   wr32(f, 36 + data_len);
   std::fwrite("WAVE", 1, 4, f);
   std::fwrite("fmt ", 1, 4, f);
   wr32(f, 16);
   wr16(f, 3); /* IEEE float */
   wr16(f, static_cast<uint16_t>(channels));
   wr32(f, static_cast<uint32_t>(rate));
   wr32(f, static_cast<uint32_t>(rate * channels * 4));
   wr16(f, static_cast<uint16_t>(channels * 4));
   wr16(f, 32);
   std::fwrite("data", 1, 4, f);
   wr32(f, data_len);
   if (data_len)
      std::fwrite(samples.data(), 1, data_len, f);
   std::fclose(f);
   return true;
}

static void to_stereo(const WavData &in, std::vector<float> *out) {
   int frames = in.frames();
   out->resize(static_cast<size_t>(frames) * 2);
   for (int i = 0; i < frames; ++i) {
      float l = in.samples[static_cast<size_t>(i) * in.channels];
      float r = in.channels >= 2 ? in.samples[static_cast<size_t>(i) * in.channels + 1] : l;
      (*out)[static_cast<size_t>(i) * 2] = l;
      (*out)[static_cast<size_t>(i) * 2 + 1] = r;
   }
}

/* ------------------------------------------------------------------ */
/* State memory streams                                               */
/* ------------------------------------------------------------------ */

struct MemStream {
   std::string data;
   size_t pos;
};

static int64_t CLAP_ABI mem_write(const clap_ostream_t *s, const void *buf, uint64_t size) {
   MemStream *m = static_cast<MemStream *>(s->ctx);
   m->data.append(static_cast<const char *>(buf), static_cast<size_t>(size));
   return static_cast<int64_t>(size);
}
static int64_t CLAP_ABI mem_read(const clap_istream_t *s, void *buf, uint64_t size) {
   MemStream *m = static_cast<MemStream *>(s->ctx);
   size_t avail = m->data.size() - m->pos;
   size_t n = size < avail ? static_cast<size_t>(size) : avail;
   if (n)
      std::memcpy(buf, m->data.data() + m->pos, n);
   m->pos += n;
   return static_cast<int64_t>(n);
}

static std::string hex_encode(const std::string &s) {
   static const char h[] = "0123456789abcdef";
   std::string o;
   for (size_t i = 0; i < s.size(); ++i) {
      unsigned char c = static_cast<unsigned char>(s[i]);
      o.push_back(h[c >> 4]);
      o.push_back(h[c & 15]);
   }
   return o;
}

static bool load_state_text(LoadedPlugin *lp, const std::string &text) {
   MemStream ms;
   ms.data = text;
   ms.pos = 0;
   clap_istream_t is;
   is.ctx = &ms;
   is.read = &mem_read;
   return lp->state && lp->state->load(lp->plugin, &is);
}

/* ------------------------------------------------------------------ */
/* Commands                                                           */
/* ------------------------------------------------------------------ */

static bool validate_listing(LoadedPlugin *lp, bool print) {
   if (!lp->params || !lp->ports || !lp->state || !lp->gui) {
      check(false, "required extensions present (params=%p ports=%p state=%p gui=%p)",
            (void *)lp->params, (void *)lp->ports, (void *)lp->state, (void *)lp->gui);
      return false;
   }
   const clap_plugin_descriptor_t *d = lp->plugin->desc;
   check(d && std::strcmp(d->id, "com.srswow.wrapper") == 0, "descriptor id = %s",
         d ? d->id : "(null)");
   check(d && d->description && std::strlen(d->description) > 20, "descriptor description present");

   uint32_t count = lp->params->count(lp->plugin);
   check(count == 84, "param count == 84 (got %u)", count);

   uint32_t in_count = lp->ports->count(lp->plugin, true);
   uint32_t out_count = lp->ports->count(lp->plugin, false);
   check(in_count == 1 && out_count == 1, "one stereo input and output port (%u/%u)", in_count,
         out_count);
   for (int is_in = 0; is_in < 2; ++is_in) {
      clap_audio_port_info_t pi;
      bool ok = lp->ports->get(lp->plugin, 0, is_in != 0, &pi);
      check(ok && pi.channel_count == 2 && std::strcmp(pi.port_type, CLAP_PORT_STEREO) == 0,
            "port %s: name='%s' channels=%u type=%s in_place_pair=%u",
            is_in ? "in" : "out", pi.name, pi.channel_count, pi.port_type, pi.in_place_pair);
   }

   check(lp->meta != nullptr, "metadata extension present");
   if (!lp->meta) {
      return false;
   }
   check(lp->meta->version == SRS_CLAP_EXT_METADATA_VERSION, "metadata version = %u",
         lp->meta->version);
   check(lp->meta->engine_count == ENGINE_COUNT, "metadata engine_count = %u (expected %d)",
         lp->meta->engine_count, ENGINE_COUNT);
   for (uint32_t e = 0; e < lp->meta->engine_count; ++e) {
      const srs_engine_meta_t *em = lp->meta->get_engine(lp->plugin, e);
      if (!em) {
         check(false, "engine meta %u present", e);
         continue;
      }
      check(em->id && em->id[0] && em->name && em->name[0], "engine %u: %s", e, em->name);
      check(em->description && std::strlen(em->description) > 30, "engine %u description (%u chars)",
            e, em->description ? static_cast<unsigned>(std::strlen(em->description)) : 0u);
      check(em->win32_dll && em->win32_dll[0], "engine %u win32 dll: %s", e, em->win32_dll);
      if (print) {
         std::printf("\nEngine %u: %s  [%s]\n  id=%s  short=%s  win32=%s win64=%s requires32=%u\n"
                     "  CLSID=%s\n  IID=%s\n  description: %s\n  params: %u\n",
                     e, em->name, engine_def(static_cast<int>(e))->module, em->id, em->short_name, em->win32_dll,
                     em->win64_dll, em->requires_32bit, em->clsid, em->iid, em->description,
                     em->param_count);
      }
      uint32_t meta_params = 0;
      for (uint32_t i = 0;; ++i) {
         const srs_param_meta_t *pm = lp->meta->get_param(lp->plugin, e, i);
         if (!pm)
            break;
         ++meta_params;
         bool ok = pm->id >= kParamIdBase && pm->clap_name && pm->clap_name[0] &&
                   pm->display_name && pm->display_name[0] && pm->unit && pm->unit[0] &&
                   pm->description && std::strlen(pm->description) > 8 &&
                   pm->min_value <= pm->default_value && pm->default_value <= pm->max_value;
         if (!ok)
            check(false, "engine %u param %u metadata incomplete (%s)", e, i,
                  pm->clap_name ? pm->clap_name : "?");
         if (pm->kind == SRS_PARAM_KIND_CHOICE) {
            if (pm->choice_count == 0 || !pm->choice_values || !pm->choice_texts)
               check(false, "engine %u param %u choice table missing", e, i);
            else
               for (uint32_t c = 0; c < pm->choice_count; ++c)
                  if (!pm->choice_texts[c] || !pm->choice_texts[c][0])
                     check(false, "engine %u param %u choice text %u empty", e, i, c);
         }
         if (print) {
            std::printf("  [%2u] id=%u %-22s name=\"%s\" kind=%u prop=%d range=[%g,%g] def=%g unit=\"%s\"\n"
                        "       desc: %s\n",
                        i, pm->id, pm->clap_name, pm->display_name, pm->kind, pm->prop_index,
                        pm->min_value, pm->max_value, pm->default_value, pm->unit,
                        pm->description);
            if (pm->kind == SRS_PARAM_KIND_CHOICE) {
               std::printf("       choices:");
               for (uint32_t c = 0; c < pm->choice_count; ++c)
                  std::printf(" %u=%s(prop %d)", c, pm->choice_texts[c], pm->choice_values[c]);
               std::printf("\n");
            }
         }
      }
      check(meta_params == em->param_count, "engine %u metadata param count %u == %u", e,
            meta_params, em->param_count);
   }
   check(lp->meta->get_engine(lp->plugin, ENGINE_COUNT) == nullptr,
         "metadata get_engine out of range returns null");
   check(lp->meta->get_param(lp->plugin, ENGINE_COUNT, 0) == nullptr,
         "metadata get_param out of range returns null");
   check(!engine_available(ENGINE_WOWXT) && last_available_engine() == 3,
         "WOW XT engine disabled; last available engine = %d", last_available_engine());
   {
      clap_param_info_t engine_info;
      std::memset(&engine_info, 0, sizeof(engine_info));
      check(lp->params->get_info(lp->plugin, 0, &engine_info) &&
                engine_info.min_value == 0.0 && engine_info.max_value == 3.0 &&
                engine_info.default_value == 0.0,
            "engine selector range is 0..3 (got %g..%g def %g)", engine_info.min_value,
            engine_info.max_value, engine_info.default_value);
   }

   /* Validate CLAP param info consistency with metadata and roundtrip text conversion. */
   uint32_t meta_total = 1;
   for (uint32_t e = 0; e < ENGINE_COUNT; ++e) {
      const srs_engine_meta_t *em = lp->meta->get_engine(lp->plugin, e);
      if (em)
         meta_total += em->param_count;
   }
   check(meta_total == count, "metadata total params %u == CLAP count %u", meta_total, count);

   bool all_ok = true;
   for (uint32_t pi = 0; pi < count; ++pi) {
      clap_param_info_t info;
      std::memset(&info, 0, sizeof(info));
      if (!lp->params->get_info(lp->plugin, pi, &info)) {
         check(false, "get_info(%u) failed", pi);
         all_ok = false;
         continue;
      }
      if (!info.name[0] || !info.module[0] || !(info.min_value <= info.default_value) ||
          !(info.default_value <= info.max_value)) {
         check(false, "param %u info invalid: name='%s' module='%s'", pi, info.name, info.module);
         all_ok = false;
      }
      double v = 0.0;
      if (!lp->params->get_value(lp->plugin, info.id, &v)) {
         check(false, "get_value(%u) failed", info.id);
         all_ok = false;
      }
      char text[256];
      if (!lp->params->value_to_text(lp->plugin, info.id, info.default_value, text, sizeof(text))) {
         check(false, "value_to_text(%u) failed", info.id);
         all_ok = false;
         text[0] = '\0';
      }
      double back = -12345.0;
      if (!lp->params->text_to_value(lp->plugin, info.id, text, &back)) {
         check(false, "text_to_value(%u, \"%s\") failed", info.id, text);
         all_ok = false;
      } else if (std::fabs(back - info.default_value) > 1e-6) {
         check(false, "text roundtrip param %u default %g -> '%s' -> %g", info.id,
               info.default_value, text, back);
         all_ok = false;
      }
      if (print) {
         std::printf("CLAP[%2u] id=%4u flags=0x%x module=\"%s\" name=\"%s\" [%g..%g] def=%g text=\"%s\"\n",
                     pi, info.id, info.flags, info.module, info.name, info.min_value,
                     info.max_value, info.default_value, text);
      }
   }
   check(all_ok, "all CLAP params have valid info, get_value, and text roundtrip");
   return all_ok;
}

static bool cmd_list(LoadedPlugin *lp) {
   bool ok = validate_listing(lp, true);
   std::printf("\n%s\n", lp->meta && lp->meta->get_loading_status
                              ? lp->meta->get_loading_status(lp->plugin)
                              : "(no status)");
   return ok && g_failures == 0;
}

struct ProcessOptions {
   const char *in_path;
   const char *out_path;
   int engine;
   int rate;
   uint32_t block;
   int switch_at;
   int switch_engine;
   bool in_place;
   bool have_switch;
   std::vector<std::pair<clap_id, double>> sets;
};

static bool run_process(LoadedPlugin *lp, const ProcessOptions &opt, std::vector<float> *out_audio,
                        int *out_rate) {
   WavData in;
   if (!read_wav(opt.in_path, &in))
      return false;
   std::vector<float> input;
   to_stereo(in, &input);
   int frames = static_cast<int>(input.size() / 2);
   int rate = opt.rate > 0 ? opt.rate : in.sample_rate;
   uint32_t block = opt.block > 0 ? opt.block : 1024;

   if (lp->ctx.log_errors > 0 || lp->ctx.log_infos > 0)
      std::fprintf(stderr, "(init log counts: info=%d err=%d)\n", lp->ctx.log_infos,
                   lp->ctx.log_errors);

   /* Apply engine selection and param sets through the params flush path (before activate). */
   if (opt.engine >= 0)
      add_param_event(&lp->events.list, kEngineParamId, static_cast<double>(opt.engine));
   for (size_t i = 0; i < opt.sets.size(); ++i)
      add_param_event(&lp->events.list, opt.sets[i].first, opt.sets[i].second);
   if (!lp->events.list.values.empty()) {
      flush_param_events(lp);
      pump_callbacks(lp);
   }

   uint32_t max_frames = block > 1024 ? block : 1024;
   if (!lp->plugin->activate(lp->plugin, static_cast<double>(rate), 1, max_frames)) {
      check(false, "activate failed");
      return false;
   }
   if (lp->plugin->start_processing)
      lp->plugin->start_processing(lp->plugin);
   pump_callbacks(lp);

   std::vector<float> output(input.size(), 0.0f);
   std::vector<float> in_buf(static_cast<size_t>(block) * 2, 0.0f);
   std::vector<float> out_buf(static_cast<size_t>(block) * 2, 0.0f);

   auto process_range = [&](int start, int end) {
      for (int off = start; off < end; off += static_cast<int>(block)) {
         uint32_t n = static_cast<uint32_t>(end - off);
         if (n > block)
            n = block;
         for (uint32_t i = 0; i < n; ++i) {
            in_buf[i] = input[2 * (off + i)];
            in_buf[n+i] = input[2 * (off + i)+1];
         }
         if (opt.in_place) {
            float *chans[2] = {in_buf.data(), in_buf.data() + n};
            clap_audio_buffer_t ab;
            std::memset(&ab, 0, sizeof(ab));
            ab.data32 = chans;
            ab.channel_count = 2;
            clap_process_t proc;
            std::memset(&proc, 0, sizeof(proc));
            proc.frames_count = n;
            proc.audio_inputs = &ab;
            proc.audio_inputs_count = 1;
            proc.audio_outputs = &ab;
            proc.audio_outputs_count = 1;
            clap_process_status st = lp->plugin->process(lp->plugin, &proc);
            if (st == CLAP_PROCESS_ERROR) {
               check(false, "process returned ERROR");
               return false;
            }
         } else {
            float *ich[2] = {in_buf.data(), in_buf.data() + n};
            float *och[2] = {out_buf.data(), out_buf.data() + n};
            clap_audio_buffer_t ib, ob;
            std::memset(&ib, 0, sizeof(ib));
            std::memset(&ob, 0, sizeof(ob));
            ib.data32 = ich;
            ib.channel_count = 2;
            ob.data32 = och;
            ob.channel_count = 2;
            clap_process_t proc;
            std::memset(&proc, 0, sizeof(proc));
            proc.frames_count = n;
            proc.audio_inputs = &ib;
            proc.audio_inputs_count = 1;
            proc.audio_outputs = &ob;
            proc.audio_outputs_count = 1;
            clap_process_status st = lp->plugin->process(lp->plugin, &proc);
            if (st == CLAP_PROCESS_ERROR) {
               check(false, "process returned ERROR");
               return false;
            }
         }
         const auto &result = opt.in_place ? in_buf : out_buf;
         for (uint32_t i = 0; i < n; ++i) {
            output[2 * (off+i)] = result[i];
            output[2 * (off+i)+1] = result[n+i];
         }
      }
      return true;
   };

   int switch_at = opt.have_switch ? opt.switch_at : frames;
   if (switch_at < 0)
      switch_at = 0;
   if (switch_at > frames)
      switch_at = frames;
   if (!process_range(0, switch_at))
      return false;
   if (opt.have_switch) {
      if (opt.switch_engine >= 0) {
         int before_cb = lp->ctx.callback_requests;
         add_param_event(&lp->events.list, kEngineParamId,
                         static_cast<double>(opt.switch_engine));
         flush_param_events(lp);
         bool requested = lp->ctx.callback_requests > before_cb;
         if (!requested) {
            check(false, "engine switch during active processing did not request_callback");
            return false;
         }
         pump_callbacks(lp);
      }
      if (!process_range(switch_at, frames))
         return false;
   }

   if (lp->plugin->stop_processing)
      lp->plugin->stop_processing(lp->plugin);
   lp->plugin->deactivate(lp->plugin);
   pump_callbacks(lp);

   *out_audio = output;
   *out_rate = rate;
   return true;
}

static bool cmd_process(LoadedPlugin *lp, const ProcessOptions &opt, const char *state_out) {
   if (opt.in_path && opt.out_path) {
      std::vector<float> output;
      int rate = 0;
      if (!run_process(lp, opt, &output, &rate))
         return false;
      if (!write_wav_float(opt.out_path, rate, 2, output))
         return false;
      double peak = 0.0, energy = 0.0;
      for (size_t i = 0; i < output.size(); ++i) {
         double a = std::fabs(output[i]);
         if (a > peak)
            peak = a;
         energy += static_cast<double>(output[i]) * output[i];
      }
      std::fprintf(stderr, "processed %zu frames at %d Hz, peak=%.6f rms=%.6f\n",
                   output.size() / 2, rate, peak,
                   output.empty() ? 0.0 : std::sqrt(energy / output.size()));
   }
   if (state_out) {
      MemStream ms;
      ms.pos = 0;
      clap_ostream_t os;
      os.ctx = &ms;
      os.write = &mem_write;
      if (!lp->state || !lp->state->save(lp->plugin, &os)) {
         check(false, "state.save failed");
         return false;
      }
      FILE *f = std::fopen(state_out, "wb");
      if (!f) {
         check(false, "cannot write state file %s", state_out);
         return false;
      }
      std::fwrite(ms.data.data(), 1, ms.data.size(), f);
      std::fclose(f);
   }
   const char *status =
       lp->meta && lp->meta->get_loading_status ? lp->meta->get_loading_status(lp->plugin) : "";
   std::printf("status: %s\n", status);
   return true;
}

static bool cmd_selftest(LoadedPlugin *lp, const char *wav_path) {
   bool ok = validate_listing(lp, false);

   /* --- state roundtrip through in-memory streams --- */
   {
      clap_id set_gain_id = 0;
      bool found_gain = false;
      for (uint32_t e = 0; e < ENGINE_COUNT && !found_gain; ++e) {
         const srs_engine_meta_t *em = lp->meta->get_engine(lp->plugin, e);
         for (uint32_t i = 0; i < em->param_count; ++i) {
            const srs_param_meta_t *pm = lp->meta->get_param(lp->plugin, e, i);
            if (pm && std::strcmp(pm->clap_name, "InputGain") == 0 && pm->kind == SRS_PARAM_KIND_FLOAT) {
               set_gain_id = pm->id;
               found_gain = true;
               break;
            }
         }
      }
      check(found_gain, "found a float InputGain parameter for state test");
      if (found_gain) {
         double orig = 0.0;
         lp->params->get_value(lp->plugin, set_gain_id, &orig);
         double target = orig > 0.6 ? 0.42 : 0.77;
         add_param_event(&lp->events.list, set_gain_id, target);
         flush_param_events(lp);
         MemStream ms;
         ms.pos = 0;
         clap_ostream_t os;
         os.ctx = &ms;
         os.write = &mem_write;
         bool saved = lp->state->save(lp->plugin, &os);
         check(saved && ms.data.find("srswow-wrapper-state=1") == 0, "state.save wrote magic header");
         check(ms.data.find("config.4.path_hex=") != std::string::npos,
               "state contains per-engine config lines");
         double changed = target > 0.5 ? 0.11 : 0.88;
         add_param_event(&lp->events.list, set_gain_id, changed);
         flush_param_events(lp);
         bool loaded = load_state_text(lp, ms.data);
         double after = -1.0;
         lp->params->get_value(lp->plugin, set_gain_id, &after);
         check(loaded && std::fabs(after - target) < 1e-5, "state roundtrip restored %g (got %g)",
               target, after);
         /* invalid state must be rejected without changing values */
         bool bad = load_state_text(lp, "not-a-state\n");
         double after_bad = -1.0;
         lp->params->get_value(lp->plugin, set_gain_id, &after_bad);
         check(!bad && std::fabs(after_bad - target) < 1e-5,
               "invalid state rejected and values preserved");
         bool legacy = load_state_text(lp, "srswow-clap-state=1\nengine=0\n");
         check(legacy, "legacy state magic accepted");
         if (legacy)
            load_state_text(lp, ms.data);
         add_param_event(&lp->events.list, set_gain_id, orig);
         flush_param_events(lp);
      }
   }

   /* --- default loading status --- */
   {
      const char *st = lp->meta->get_loading_status(lp->plugin);
      check(st && std::strstr(st, "Loaded SRS") != nullptr, "default engine loaded: %s",
            st ? st : "");
      check(st && std::strstr(st, "DLL version 1.1.3.0") != nullptr,
            "default status includes engine DLL version");
   }

   /* --- process with two engines and runtime switch --- */
   {
      std::vector<float> input;
      int rate = 44100;
      if (wav_path && *wav_path) {
         WavData w;
         if (read_wav(wav_path, &w)) {
            to_stereo(w, &input);
            rate = w.sample_rate;
         }
      }
      if (input.empty()) {
         int frames = 4096;
         input.resize(static_cast<size_t>(frames) * 2);
         for (int i = 0; i < frames; ++i) {
            float v = 0.4f * std::sin(2.0f * 3.14159265f * 440.0f * i / rate);
            input[static_cast<size_t>(i) * 2] = v;
            input[static_cast<size_t>(i) * 2 + 1] = 0.5f * v;
         }
      }
      if (input.size() < 2048)
         input.resize(2048);
      int frames = static_cast<int>(input.size() / 2);

      /* engine 0 (WOWHD) */
      add_param_event(&lp->events.list, kEngineParamId, 0.0);
      flush_param_events(lp);
      pump_callbacks(lp);
      if (!lp->plugin->activate(lp->plugin, rate, 1, 1024)) {
         check(false, "activate for selftest failed");
         return false;
      }
      lp->plugin->start_processing(lp->plugin);
      std::vector<float> out0(static_cast<size_t>(frames) * 2, 0.0f);
      std::vector<float> out1(static_cast<size_t>(frames) * 2, 0.0f);
      std::vector<float> ib(1024 * 2), ob(1024 * 2);
      for (int off = 0; off < frames; off += 1024) {
         uint32_t n = static_cast<uint32_t>(frames - off);
         if (n > 1024)
            n = 1024;
         std::memcpy(ib.data(), &input[static_cast<size_t>(off) * 2], n * 2 * sizeof(float));
         float *ich[2] = {ib.data(), ib.data() + n};
         float *och[2] = {ob.data(), ob.data() + n};
         clap_audio_buffer_t a, b;
         std::memset(&a, 0, sizeof(a));
         std::memset(&b, 0, sizeof(b));
         a.data32 = ich;
         a.channel_count = 2;
         b.data32 = och;
         b.channel_count = 2;
         clap_process_t pr;
         std::memset(&pr, 0, sizeof(pr));
         pr.frames_count = n;
         pr.audio_inputs = &a;
         pr.audio_inputs_count = 1;
         pr.audio_outputs = &b;
         pr.audio_outputs_count = 1;
         lp->plugin->process(lp->plugin, &pr);
         std::memcpy(&out0[static_cast<size_t>(off) * 2], ob.data(), n * 2 * sizeof(float));
      }
      std::string status0 = lp->meta->get_loading_status(lp->plugin);
      check(status0.find("SRS WOW HD") != std::string::npos &&
                status0.find("DLL version 1.1.3.0") != std::string::npos,
            "engine 0 status: %s", status0.c_str());

      /* Engine 4 (COM_WOWXT) is disabled: selecting it falls back to engine 0. */
      {
         add_param_event(&lp->events.list, kEngineParamId, 4.0);
         flush_param_events(lp);
         pump_callbacks(lp);
         double selected = -1.0;
         lp->params->get_value(lp->plugin, kEngineParamId, &selected);
         check(std::fabs(selected) < 1e-9, "disabled engine 4 falls back to engine 0 (got %g)",
               selected);
         std::string status_disabled = lp->meta->get_loading_status(lp->plugin);
         check(status_disabled.find("SRS WOW HD") != std::string::npos,
               "engine 0 remains loaded after selecting disabled engine 4: %s",
               status_disabled.c_str());
      }

      /* Switch engine while active: must be deferred to request_callback/on_main_thread. */
      int cb_before = lp->ctx.callback_requests;
      add_param_event(&lp->events.list, kEngineParamId, 1.0);
      flush_param_events(lp);
      check(lp->ctx.callback_requests > cb_before,
            "active engine switch requested main-thread callback");
      /* Before the main-thread callback runs, the old engine must keep
       * processing instead of falling back to dry passthrough. */
      {
         const uint32_t n = 1024;
         std::memcpy(ib.data(), &input[0], n * 2 * sizeof(float));
         float *ich[2] = {ib.data(), ib.data() + n};
         float *och[2] = {ob.data(), ob.data() + n};
         clap_audio_buffer_t a, b;
         std::memset(&a, 0, sizeof(a));
         std::memset(&b, 0, sizeof(b));
         a.data32 = ich;
         a.channel_count = 2;
         b.data32 = och;
         b.channel_count = 2;
         clap_process_t pr;
         std::memset(&pr, 0, sizeof(pr));
         pr.frames_count = n;
         pr.audio_inputs = &a;
         pr.audio_inputs_count = 1;
         pr.audio_outputs = &b;
         pr.audio_outputs_count = 1;
         lp->plugin->process(lp->plugin, &pr);
         double d = 0.0;
         for (uint32_t i = 0; i < n * 2; ++i)
            d += std::fabs(ob[i] - ib[i]);
         d /= (n * 2);
         check(d > 1e-4,
               "pending engine switch keeps old engine processing (mean diff %.6f)", d);
         std::string status_pending = lp->meta->get_loading_status(lp->plugin);
         check(status_pending.find("SRS WOW HD") != std::string::npos,
               "old engine still active before main-thread reload: %s", status_pending.c_str());
      }
      pump_callbacks(lp);
      std::string status1 = lp->meta->get_loading_status(lp->plugin);
      check(status1.find("SRS Headphone 360") != std::string::npos &&
                status1.find("DLL version 1.1.0.0") != std::string::npos,
            "engine 1 loaded after callback: %s", status1.c_str());

      for (int off = 0; off < frames; off += 1024) {
         uint32_t n = static_cast<uint32_t>(frames - off);
         if (n > 1024)
            n = 1024;
         std::memcpy(ib.data(), &input[static_cast<size_t>(off) * 2], n * 2 * sizeof(float));
         float *ich[2] = {ib.data(), ib.data() + n};
         float *och[2] = {ob.data(), ob.data() + n};
         clap_audio_buffer_t a, b;
         std::memset(&a, 0, sizeof(a));
         std::memset(&b, 0, sizeof(b));
         a.data32 = ich;
         a.channel_count = 2;
         b.data32 = och;
         b.channel_count = 2;
         clap_process_t pr;
         std::memset(&pr, 0, sizeof(pr));
         pr.frames_count = n;
         pr.audio_inputs = &a;
         pr.audio_inputs_count = 1;
         pr.audio_outputs = &b;
         pr.audio_outputs_count = 1;
         lp->plugin->process(lp->plugin, &pr);
         std::memcpy(&out1[static_cast<size_t>(off) * 2], ob.data(), n * 2 * sizeof(float));
      }
      double diff = 0.0, peak0 = 0.0, peak1 = 0.0;
      for (size_t i = 0; i < out0.size(); ++i) {
         diff += std::fabs(out0[i] - out1[i]);
         peak0 = std::fmax(peak0, std::fabs(out0[i]));
         peak1 = std::fmax(peak1, std::fabs(out1[i]));
      }
      check(peak0 > 1e-5 && peak1 > 1e-5, "both engines produced audio (peaks %.6f, %.6f)", peak0,
            peak1);
      check(diff > 1e-4, "engine 0 and engine 1 outputs differ (mean diff %.6f)",
            diff / out0.size());

      /* in-place processing must work (output buffer == input buffer). */
      {
         int cb = lp->ctx.callback_requests;
         std::vector<float> buf(1024 * 2);
         for (int i = 0; i < 1024 * 2; ++i)
            buf[i] = input[i];
         std::vector<float> expected(1024 * 2);
         std::memcpy(expected.data(), buf.data(), 1024 * 2 * sizeof(float));
         float *ich[2] = {buf.data(), buf.data() + 1024};
         clap_audio_buffer_t a;
         std::memset(&a, 0, sizeof(a));
         a.data32 = ich;
         a.channel_count = 2;
         clap_process_t pr;
         std::memset(&pr, 0, sizeof(pr));
         pr.frames_count = 1024;
         pr.audio_inputs = &a;
         pr.audio_inputs_count = 1;
         pr.audio_outputs = &a;
         pr.audio_outputs_count = 1;
         lp->plugin->process(lp->plugin, &pr);
         double d = 0.0;
         for (int i = 0; i < 1024 * 2; ++i)
            d += std::fabs(buf[i] - expected[i]);
         check(d > 1e-4, "in-place process modified buffer (mean diff %.6f)", d / (1024 * 2));
         (void)cb;
      }

      /* Per-param live update on engine 1 (HP360 InputGain is a safe [0,1] float). */
      {
         clap_id gain_id = 0;
         bool found = false;
         for (uint32_t i = 0; i < lp->meta->get_engine(lp->plugin, 1)->param_count; ++i) {
            const srs_param_meta_t *pm = lp->meta->get_param(lp->plugin, 1, i);
            if (pm && std::strcmp(pm->clap_name, "InputGain") == 0) {
               gain_id = pm->id;
               found = true;
               break;
            }
         }
         if (found) {
            int err_before = lp->ctx.log_errors;
            add_param_event(&lp->events.list, gain_id, 0.25);
            flush_param_events(lp);
            check(lp->ctx.log_errors == err_before, "live param update accepted");
            double v = 0.0;
            lp->params->get_value(lp->plugin, gain_id, &v);
            check(std::fabs(v - 0.25) < 1e-6, "live param value stored (%g)", v);
         }
      }

      lp->plugin->stop_processing(lp->plugin);
      lp->plugin->deactivate(lp->plugin);
      pump_callbacks(lp);

      /* --- load failure => dry passthrough --- */
      {
         std::string bad_state = "srswow-wrapper-state=1\nengine=0\n"
                                 "config.0.mode=path\n"
                                 "config.0.path_hex=" +
                                 hex_encode("Z:\\srswow-wrapper-does-not-exist\\missing.dll") + "\n";
         bool loaded = load_state_text(lp, bad_state);
         lp->plugin->activate(lp->plugin, rate, 1, 1024);
         std::vector<float> dry(1024 * 2, 0.0f);
         float *och[2] = {dry.data(), dry.data() + 1024};
         std::vector<float> in_copy(1024 * 2);
         std::memcpy(in_copy.data(), input.data(), 1024 * 2 * sizeof(float));
         float *ich2[2] = {in_copy.data(), in_copy.data() + 1024};
         clap_audio_buffer_t a, b;
         std::memset(&a, 0, sizeof(a));
         std::memset(&b, 0, sizeof(b));
         a.data32 = ich2;
         a.channel_count = 2;
         b.data32 = och;
         b.channel_count = 2;
         clap_process_t pr;
         std::memset(&pr, 0, sizeof(pr));
         pr.frames_count = 1024;
         pr.audio_inputs = &a;
         pr.audio_inputs_count = 1;
         pr.audio_outputs = &b;
         pr.audio_outputs_count = 1;
         lp->plugin->start_processing(lp->plugin);
         bool same = lp->plugin->process(lp->plugin, &pr) != CLAP_PROCESS_ERROR;
         lp->plugin->stop_processing(lp->plugin);
         for (int i = 0; i < 1024 * 2; ++i)
            if (och[0][i] != in_copy[i])
               same = false;
         std::string st = lp->meta->get_loading_status(lp->plugin);
         check(loaded && same && st.find("failed") != std::string::npos,
               "load failure -> dry passthrough; status: %s", st.c_str());
         lp->plugin->deactivate(lp->plugin);
         load_state_text(lp, "srswow-wrapper-state=1\nengine=0\n");
      }
   }

   /* --- GUI create/destroy (does not require a display to succeed) --- */
   if (lp->gui) {
      bool api_ok = lp->gui->is_api_supported(lp->plugin, CLAP_WINDOW_API_WIN32, false);
      bool created = lp->gui->create(lp->plugin, CLAP_WINDOW_API_WIN32, false);
      uint32_t w = 0, h = 0;
      bool size_ok = created && lp->gui->get_size(lp->plugin, &w, &h);
      check(api_ok, "GUI reports win32 embedded support");
      check(created && size_ok && w > 0 && h > 0, "GUI create/get_size: %ux%u", w, h);
      if (created) {
         if (lp->gui->set_scale) {
            uint32_t sw = 0, sh = 0;
            bool s15 = lp->gui->set_scale(lp->plugin, 1.5);
            bool g15 = lp->gui->get_size(lp->plugin, &sw, &sh);
            check(s15 && g15 && sw == 1080 && sh == 1200,
                  "GUI set_scale(1.5) -> %ux%u", sw, sh);
            uint32_t nw = 0, nh = 0;
            bool s10 = lp->gui->set_scale(lp->plugin, 1.0);
            bool g10 = lp->gui->get_size(lp->plugin, &nw, &nh);
            check(s10 && g10 && nw == 720 && nh == 800,
                  "GUI set_scale(1.0) -> %ux%u", nw, nh);
         }
         lp->gui->destroy(lp->plugin);
      }
   }

   std::printf("\nstatus: %s\n", lp->meta->get_loading_status(lp->plugin));
   return ok && g_failures == 0;
}

static bool cmd_gui_test(LoadedPlugin *lp) {
   if (!lp->gui) {
      check(false, "clap.gui extension missing");
      return false;
   }
   check(lp->gui->is_api_supported(lp->plugin, CLAP_WINDOW_API_WIN32, false),
         "win32 embedded supported");
   check(lp->gui->is_api_supported(lp->plugin, CLAP_WINDOW_API_WIN32, true),
         "win32 floating supported");
   const char *pref_api = nullptr;
   bool pref_float = false;
   bool pref_ok = lp->gui->get_preferred_api(lp->plugin, &pref_api, &pref_float);
   check(pref_ok && pref_api && std::strcmp(pref_api, CLAP_WINDOW_API_WIN32) == 0 && !pref_float,
         "preferred api = %s floating=%d", pref_api ? pref_api : "?", pref_float ? 1 : 0);

   /* Floating window test */
   bool fcreated = lp->gui->create(lp->plugin, nullptr, true);
   check(fcreated, "floating GUI create");
   if (fcreated) {
      uint32_t w = 0, h = 0;
      bool gs = lp->gui->get_size(lp->plugin, &w, &h);
      check(gs && w > 0 && h > 0, "floating size %ux%u", w, h);
      lp->gui->suggest_title(lp->plugin, "SRSWOW Wrapper Test");
      bool shown = lp->gui->show(lp->plugin);
      check(shown, "floating GUI show");
      int hold_iters = 20;
      if (const char *hold = std::getenv("SRS_PROBE_HOLD_MS")) {
         int ms = std::atoi(hold);
         if (ms > 0)
            hold_iters = ms / 10;
      }
      MSG msg;
      for (int i = 0; i < hold_iters; ++i) {
         while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
         }
         Sleep(10);
      }
      bool hidden = lp->gui->hide(lp->plugin);
      check(hidden, "floating GUI hide");
      lp->gui->destroy(lp->plugin);
   }

   /* Embedded window test with a plain Win32 parent */
   WNDCLASSW wc;
   std::memset(&wc, 0, sizeof(wc));
   wc.lpfnWndProc = DefWindowProcW;
   wc.hInstance = GetModuleHandleW(nullptr);
   wc.lpszClassName = L"SrsClapProbeHostWindow";
   RegisterClassW(&wc);
   HWND parent = CreateWindowExW(0, wc.lpszClassName, L"probe host", WS_OVERLAPPEDWINDOW,
                                 0, 0, 700, 500, nullptr, nullptr, wc.hInstance, nullptr);
   check(parent != nullptr, "created host parent window");
   bool ecreated = lp->gui->create(lp->plugin, CLAP_WINDOW_API_WIN32, false);
   check(ecreated, "embedded GUI create");
   if (ecreated && parent) {
      clap_window_t win;
      std::memset(&win, 0, sizeof(win));
      win.api = CLAP_WINDOW_API_WIN32;
      win.win32 = parent;
      bool parent_ok = lp->gui->set_parent(lp->plugin, &win);
      uint32_t w = 0, h = 0;
      lp->gui->get_size(lp->plugin, &w, &h);
      check(parent_ok, "embedded GUI set_parent");
      HWND editor = GetWindow(parent, GW_CHILD);
      HWND panel = find_child_class(editor, L"SRSWOWWrapperParamPanel");
      check(editor && panel, "parameter panel present");

      const std::wstring kExpectedAbout =
          L"SRS DLLs \u00A9 2006 SRS Labs, Inc. FOCUS, TruBass, WOW HD, SRS and the (o) symbols "
          L"are trademarks or registered trademarks of SRS Labs, Inc. This unofficial project is not "
          L"affiliated with, endorsed by, or supported by SRS Labs, DTS, Realtek, or any other rights "
          L"holder.";
      HWND about = find_control_id(editor, 1007);
      check(about && control_text(about) == kExpectedAbout,
            "About notice has the exact SRS copyright and trademark text");
      HWND about_logo = find_control_id(editor, 1008);
      HWND engine_logo = find_control_id(editor, 1009);
      HBITMAP about_bmp =
          about_logo ? reinterpret_cast<HBITMAP>(SendMessageW(about_logo, STM_GETIMAGE, IMAGE_BITMAP, 0))
                     : nullptr;
      HBITMAP engine_bmp_before =
          engine_logo ? reinterpret_cast<HBITMAP>(SendMessageW(engine_logo, STM_GETIMAGE, IMAGE_BITMAP, 0))
                      : nullptr;
      check(about_bmp && engine_bmp_before, "SRS and engine logos are displayed");
      HWND status_edit = find_control_id(editor, 1006);
      std::wstring gui_status = status_edit ? control_text(status_edit) : L"";
      check(gui_status.find(L"DLL version ") != std::wstring::npos,
            "GUI status shows engine DLL version");

      HWND enable = find_control_id(editor, 2000);
      HWND speaker_size = find_control_id(editor, 2004);
      HWND focus = find_control_id(editor, 2007);
      check(enable && control_class(enable) == L"Button" &&
                (GetWindowLongW(enable, GWL_STYLE) & BS_TYPEMASK) == BS_AUTOCHECKBOX,
            "on/off parameter is a checkbox");
      check(speaker_size && control_class(speaker_size) == L"ComboBox" &&
                SendMessageW(speaker_size, CB_GETCOUNT, 0, 0) == 8,
            "choice parameter is a combobox with all choices");
      check(focus && control_class(focus) == L"msctls_trackbar32",
            "numeric parameter is a trackbar");

      HWND tooltip = find_plugin_tooltip(panel);
      int tool_count = tooltip ? static_cast<int>(SendMessageW(tooltip, TTM_GETTOOLCOUNT, 0, 0)) : 0;
      check(tooltip && tool_count == 38, "parameter descriptions attached as tooltips (%d tools)",
            tool_count);
      wchar_t tip_text[512] = {};
      TOOLINFOW ti;
      std::memset(&ti, 0, sizeof(ti));
      ti.cbSize = TTTOOLINFOW_V2_SIZE;
      ti.hwnd = panel;
      ti.uId = reinterpret_cast<UINT_PTR>(enable);
      ti.lpszText = tip_text;
      if (tooltip)
         SendMessageW(tooltip, TTM_GETTEXTW, 0, reinterpret_cast<LPARAM>(&ti));
      check(std::wstring(tip_text).find(L"Master switch") != std::wstring::npos,
            "tooltip text is the parameter description");

      double before = 0, after = 0;
      lp->params->get_value(lp->plugin, 1000, &before);
      int flushes_before = lp->ctx.flush_requests;
      SendMessageW(enable, BM_CLICK, 0, 0);
      lp->params->get_value(lp->plugin, 1000, &after);
      check(before == 1.0 && after == 0.0 && control_text(enable) == L"Off" &&
                lp->ctx.flush_requests > flushes_before,
            "checkbox toggled WOW HD Enable to Off");

      double choice_val = 0.0;
      SendMessageW(speaker_size, CB_SETCURSEL, 3, 0);
      SendMessageW(panel, WM_COMMAND, MAKEWPARAM(2004, CBN_SELCHANGE),
                   reinterpret_cast<LPARAM>(speaker_size));
      lp->params->get_value(lp->plugin, 1004, &choice_val);
      check(std::fabs(choice_val - 3.0) < 1e-9, "combobox changed choice param to index 3 (got %g)",
            choice_val);

      SendMessageW(focus, TBM_SETPOS, TRUE, 250);
      SendMessageW(panel, WM_HSCROLL, TB_THUMBTRACK, reinterpret_cast<LPARAM>(focus));
      double focus_val = 0.0;
      lp->params->get_value(lp->plugin, 1007, &focus_val);
      check(std::fabs(focus_val - 0.25) < 1e-6, "slider set FocusLevel to 0.25 (got %g)",
            focus_val);

      HWND cmb_engine = find_control_id(editor, 1001);
      check(cmb_engine && SendMessageW(cmb_engine, CB_GETCOUNT, 0, 0) == 4,
            "engine combobox excludes disabled WOW XT");
      SendMessageW(cmb_engine, CB_SETCURSEL, 2, 0);
      SendMessageW(editor, WM_COMMAND, MAKEWPARAM(1001, CBN_SELCHANGE),
                   reinterpret_cast<LPARAM>(cmb_engine));
      HWND out_mode = find_control_id(editor, 2000);
      HWND last_param = find_control_id(editor, 2028);
      check(out_mode && control_class(out_mode) == L"ComboBox" &&
                SendMessageW(out_mode, CB_GETCOUNT, 0, 0) == 2,
            "TSHD OutputMode rendered as a two-choice combobox");
      check(last_param != nullptr, "all 29 TSHD parameters have controls");
      HBITMAP engine_bmp_tshd =
          engine_logo ? reinterpret_cast<HBITMAP>(SendMessageW(engine_logo, STM_GETIMAGE, IMAGE_BITMAP, 0))
                      : nullptr;
      check(engine_bmp_tshd && engine_bmp_tshd != engine_bmp_before,
            "engine logo follows the selected engine");
      SCROLLINFO si;
      std::memset(&si, 0, sizeof(si));
      si.cbSize = sizeof(si);
      si.fMask = SIF_RANGE | SIF_PAGE;
      GetScrollInfo(panel, SB_VERT, &si);
      check(static_cast<int>(si.nMax + 1) > static_cast<int>(si.nPage),
            "TSHD parameter panel is scrollable (%u page of %u)", si.nPage, si.nMax + 1);
      SendMessageW(panel, WM_VSCROLL, SB_LINEDOWN, 0);
      check(GetScrollPos(panel, SB_VERT) > 0, "panel scrolls after SB_LINEDOWN");

      SendMessageW(cmb_engine, CB_SETCURSEL, 0, 0);
      SendMessageW(editor, WM_COMMAND, MAKEWPARAM(1001, CBN_SELCHANGE),
                   reinterpret_cast<LPARAM>(cmb_engine));
      double kept = 1.0;
      lp->params->get_value(lp->plugin, 1000, &kept);
      check(kept == 0.0, "engine settings persist across GUI engine switch");
      ShowWindow(parent, SW_SHOW);
      bool shown = lp->gui->show(lp->plugin);
      check(shown, "embedded GUI show");
      MSG msg;
      for (int i = 0; i < 20; ++i) {
         while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
         }
         Sleep(10);
      }
      lp->gui->hide(lp->plugin);
      lp->gui->destroy(lp->plugin);
   }
   if (parent)
      DestroyWindow(parent);
   return g_failures == 0;
}

static bool cmd_status(LoadedPlugin *lp) {
   const char *st = lp->meta && lp->meta->get_loading_status
                        ? lp->meta->get_loading_status(lp->plugin)
                        : "(no metadata extension)";
   std::printf("%s\n", st);
   return true;
}

int main(int argc, char **argv) {
   const char *plugin_path = nullptr;
   const char *command = nullptr;
   const char *in_path = nullptr;
   const char *out_path = nullptr;
   const char *state_in = nullptr;
   const char *state_out = nullptr;
   const char *engine_arg = nullptr;
   const char *mode_arg = nullptr;
   const char *dll_path_arg = nullptr;
   int rate_arg = 0;
   int block_arg = 1024;
   int switch_at = -1;
   int switch_engine = -1;
   bool in_place = false;
   std::vector<std::string> set_args;

   for (int i = 1; i < argc; ++i) {
      const char *a = argv[i];
      auto need = [&](const char *name) -> const char * {
         if (i + 1 >= argc) {
            std::fprintf(stderr, "missing value for %s\n", name);
            std::exit(2);
         }
         return argv[++i];
      };
      if (std::strcmp(a, "--plugin") == 0)
         plugin_path = need(a);
      else if (std::strcmp(a, "--list") == 0)
         command = "list";
      else if (std::strcmp(a, "--process") == 0)
         command = "process";
      else if (std::strcmp(a, "--selftest") == 0)
         command = "selftest";
      else if (std::strcmp(a, "--gui-test") == 0)
         command = "gui-test";
      else if (std::strcmp(a, "--status") == 0)
         command = "status";
      else if (std::strcmp(a, "--in") == 0)
         in_path = need(a);
      else if (std::strcmp(a, "--out") == 0)
         out_path = need(a);
      else if (std::strcmp(a, "--engine") == 0)
         engine_arg = need(a);
      else if (std::strcmp(a, "--rate") == 0)
         rate_arg = std::atoi(need(a));
      else if (std::strcmp(a, "--block") == 0)
         block_arg = std::atoi(need(a));
      else if (std::strcmp(a, "--set") == 0)
         set_args.push_back(need(a));
      else if (std::strcmp(a, "--mode") == 0)
         mode_arg = need(a);
      else if (std::strcmp(a, "--path") == 0)
         dll_path_arg = need(a);
      else if (std::strcmp(a, "--state-in") == 0)
         state_in = need(a);
      else if (std::strcmp(a, "--state-out") == 0)
         state_out = need(a);
      else if (std::strcmp(a, "--switch-at") == 0)
         switch_at = std::atoi(need(a));
      else if (std::strcmp(a, "--switch-engine") == 0)
         switch_engine = std::atoi(need(a));
      else if (std::strcmp(a, "--in-place") == 0)
         in_place = true;
      else if (std::strcmp(a, "--verbose") == 0 || std::strcmp(a, "-v") == 0)
         g_verbose = true;
      else {
         std::fprintf(stderr, "unknown option: %s\n", a);
         return 2;
      }
   }
   if (!plugin_path || !command) {
      std::fprintf(stderr, "usage: clap_probe --plugin <path> <--list|--process|--selftest|--gui-test|--status> ...\n");
      return 2;
   }

   engine_tables_init();
   LoadedPlugin lp{};
   if (!load_plugin(plugin_path, &lp))
      return 1;
   lp.ctx.quiet = !g_verbose;

   int exit_code = 1;
   if (std::strcmp(command, "list") == 0) {
      exit_code = cmd_list(&lp) ? 0 : 1;
   } else if (std::strcmp(command, "selftest") == 0) {
      exit_code = cmd_selftest(&lp, in_path) ? 0 : 1;
   } else if (std::strcmp(command, "gui-test") == 0) {
      exit_code = cmd_gui_test(&lp) ? 0 : 1;
   } else if (std::strcmp(command, "status") == 0) {
      exit_code = cmd_status(&lp) ? 0 : 1;
   } else if (std::strcmp(command, "process") == 0) {
      bool ok = true;
      if (state_in) {
         FILE *f = std::fopen(state_in, "rb");
         if (!f) {
            std::fprintf(stderr, "cannot open state file %s\n", state_in);
            ok = false;
         } else {
            std::fseek(f, 0, SEEK_END);
            long n = std::ftell(f);
            std::fseek(f, 0, SEEK_SET);
            std::string text(static_cast<size_t>(n > 0 ? n : 0), '\0');
            if (n > 0)
               std::fread(&text[0], 1, text.size(), f);
            std::fclose(f);
            if (!load_state_text(&lp, text)) {
               check(false, "state.load(%s) failed", state_in);
               ok = false;
            }
         }
      }

      int engine = engine_arg ? engine_index_from_arg(engine_arg) : -1;
      if (engine_arg && engine < 0) {
         std::fprintf(stderr, "invalid --engine: %s\n", engine_arg);
         ok = false;
      }

      /* Build synthetic state for --mode / --path when provided. */
      if ((mode_arg || dll_path_arg) && engine >= 0) {
         std::string mode = mode_arg ? mode_arg : "auto";
         std::string path = dll_path_arg ? dll_path_arg : "";
         char buf[128];
         std::snprintf(buf, sizeof(buf), "config.%d.mode=", engine);
         std::string text = "srswow-wrapper-state=1\n";
         text += "engine=" + std::to_string(engine) + "\n";
         text += std::string(buf) + mode + "\n";
         std::snprintf(buf, sizeof(buf), "config.%d.path_hex=", engine);
         text += std::string(buf) + hex_encode(path) + "\n";
         if (!load_state_text(&lp, text)) {
            check(false, "synthetic config state.load failed");
            ok = false;
         }
         // Approve only the explicit command-line path via the same UI as a user.
         if (ok && !path.empty() && mode != "com") {
            HWND parent = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 640, 502,
                                        nullptr, nullptr, nullptr, nullptr);
            clap_window_t window{};
            window.api = CLAP_WINDOW_API_WIN32;
            window.win32 = parent;
            ok = parent && lp.gui->create(lp.plugin, window.api, false) &&
                 lp.gui->set_parent(lp.plugin, &window);
            if (ok)
               SendDlgItemMessageW(GetWindow(parent, GW_CHILD), 1005, BM_CLICK, 0, 0);
            lp.gui->destroy(lp.plugin);
            if (parent)
               DestroyWindow(parent);
         }
      }

      ProcessOptions opt{};
      opt.in_path = in_path;
      opt.out_path = out_path;
      opt.engine = engine;
      opt.rate = rate_arg;
      opt.block = block_arg > 0 ? static_cast<uint32_t>(block_arg) : 1024u;
      opt.switch_at = switch_at;
      opt.switch_engine = switch_engine;
      opt.have_switch = switch_at >= 0;
      opt.in_place = in_place;

      for (size_t i = 0; i < set_args.size() && ok; ++i) {
         size_t eq = set_args[i].find('=');
         if (eq == std::string::npos) {
            std::fprintf(stderr, "invalid --set '%s' (expected name=value)\n", set_args[i].c_str());
            ok = false;
            break;
         }
         std::string name = set_args[i].substr(0, eq);
         std::string val = set_args[i].substr(eq + 1);
         clap_id id = 0;
         if (!param_id_by_name(&lp, engine, name, &id)) {
            std::fprintf(stderr, "unknown parameter '%s'\n", name.c_str());
            ok = false;
            break;
         }
         double v = 0.0;
         if (!lp.params->text_to_value(lp.plugin, id, val.c_str(), &v)) {
            std::fprintf(stderr, "invalid value '%s' for parameter '%s'\n", val.c_str(), name.c_str());
            ok = false;
            break;
         }
         opt.sets.push_back(std::make_pair(id, v));
      }

      if (ok) {
         ok = cmd_process(&lp, opt, state_out);
         exit_code = ok ? 0 : 1;
      } else {
         exit_code = 1;
      }
   }

   unload_plugin(&lp);
   return exit_code;
}
