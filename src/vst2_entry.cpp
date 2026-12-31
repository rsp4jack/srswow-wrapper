/*
 * Minimal VST 2.4 entry wrapper around the shared srs::Plugin implementation.
 * The CLAP entry in plugin.cpp and this file are linked into separate modules;
 * both drive the same engine/params/state/GUI code.
 */

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "vst2_abi.h"

#include "plugin.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr uint32_t kUniqueId = 0x53525357u; /* 'SRSW' */
constexpr int32_t kVersion = 1000;          /* 1.0.0.0 */

template <size_t N>
void copy_text(char *dst, const char *src) {
   if (!dst)
      return;
   if (!src)
      src = "";
   size_t n = std::strlen(src);
   if (n >= N)
      n = N - 1;
   std::memcpy(dst, src, n);
   dst[n] = '\0';
}

struct ParamEntry {
   clap_id id = 0;
   double min_value = 0.0;
   double max_value = 1.0;
   double default_value = 0.0;
   uint32_t flags = 0;
   std::string name;
   std::string unit;
};

const char *param_unit_for_index(uint32_t index) {
   if (index == 0)
      return "";
   uint32_t idx = index - 1;
   for (int e = 0; e < srs::ENGINE_COUNT; ++e) {
      const srs::EngineDef *ed = srs::engine_def(e);
      if (!ed)
         continue;
      if (idx < static_cast<uint32_t>(ed->param_count)) {
         const srs::ParamDef *pd = srs::param_def(e, static_cast<int>(idx));
         return (pd && pd->unit) ? pd->unit : "";
      }
      idx -= static_cast<uint32_t>(ed->param_count);
   }
   return "";
}

struct OutStream {
   std::vector<char> data;
};

struct InStream {
   const char *data;
   size_t size;
   size_t pos;
};

int64_t CLAP_ABI out_stream_write(const clap_ostream_t *stream, const void *buffer,
                                  uint64_t size) {
   OutStream *out = static_cast<OutStream *>(stream->ctx);
   if (!out || (!buffer && size))
      return -1;
   const char *p = static_cast<const char *>(buffer);
   out->data.insert(out->data.end(), p, p + static_cast<size_t>(size));
   return static_cast<int64_t>(size);
}

int64_t CLAP_ABI in_stream_read(const clap_istream_t *stream, void *buffer, uint64_t size) {
   InStream *in = static_cast<InStream *>(stream->ctx);
   if (!in || (!buffer && size))
      return -1;
   const size_t avail = in->size - in->pos;
   size_t n = static_cast<size_t>(size) < avail ? static_cast<size_t>(size) : avail;
   if (n && buffer)
      std::memcpy(buffer, in->data + in->pos, n);
   in->pos += n;
   return static_cast<int64_t>(n);
}

struct Vst2Plugin {
   AEffect effect{};
   srs::Plugin *plugin = nullptr;
   const clap_plugin_t *clap = nullptr;
   const clap_plugin_params_t *params = nullptr;
   const clap_plugin_state_t *state = nullptr;
   const clap_plugin_gui_t *gui = nullptr;
   audioMasterCallback audio_master = nullptr;

   std::vector<ParamEntry> param_cache;
   std::vector<float> last_norm;
   std::vector<char> chunk;

   double sample_rate = 44100.0;
   int32_t block_size = 1024;
   bool active = false;
   bool gui_open = false;
   int32_t program = 0;
   void *parent_hwnd = nullptr;

   ERect rect{0, 0, 0, 0};

   std::vector<float> legacy_l;
   std::vector<float> legacy_r;
   std::vector<float> dbl_in_l;
   std::vector<float> dbl_in_r;
   std::vector<float> dbl_out_l;
   std::vector<float> dbl_out_r;

   void clear_state_pointers() {
      clap = nullptr;
      params = nullptr;
      state = nullptr;
      gui = nullptr;
   }

   bool open() {
      if (plugin)
         return true;
      plugin = new srs::Plugin();
      if (!plugin->init(nullptr)) {
         delete plugin;
         plugin = nullptr;
         return false;
      }
      clap = plugin->clap_plugin();
      if (!clap) {
         plugin->destroy();
         delete plugin;
         plugin = nullptr;
         return false;
      }
      params = static_cast<const clap_plugin_params_t *>(clap->get_extension(clap, CLAP_EXT_PARAMS));
      state = static_cast<const clap_plugin_state_t *>(clap->get_extension(clap, CLAP_EXT_STATE));
      gui = static_cast<const clap_plugin_gui_t *>(clap->get_extension(clap, CLAP_EXT_GUI));
      build_param_cache();
      remember_parameters();
      return params != nullptr && state != nullptr;
   }

   void remember_parameters() {
      last_norm.resize(param_cache.size());
      for (size_t i = 0; i < param_cache.size(); ++i)
         last_norm[i] = get_parameter(static_cast<int32_t>(i));
   }

   void build_param_cache() {
      param_cache.clear();
      if (!clap || !params || !params->count || !params->get_info)
         return;
      const uint32_t count = params->count(clap);
      param_cache.reserve(count);
      for (uint32_t i = 0; i < count; ++i) {
         clap_param_info_t info;
         std::memset(&info, 0, sizeof(info));
         if (!params->get_info(clap, i, &info))
            continue;
         ParamEntry entry;
         entry.id = info.id;
         entry.min_value = info.min_value;
         entry.max_value = info.max_value;
         entry.default_value = info.default_value;
         entry.flags = info.flags;
         entry.name = info.name;
         entry.unit = param_unit_for_index(i);
         param_cache.push_back(std::move(entry));
      }
   }

   void close() {
      editor_close();
      deactivate();
      if (plugin) {
         /* clap->destroy() invokes Plugin::cb_destroy(), which deletes the
          * Plugin instance itself. */
         clap->destroy(clap);
         plugin = nullptr;
      }
      clear_state_pointers();
      chunk.clear();
      chunk.shrink_to_fit();
   }

   bool activate() {
      if (!plugin || !clap || active)
         return active;
      const double sr = sample_rate > 0.0 ? sample_rate : 44100.0;
      uint32_t max_frames = block_size > 0 ? static_cast<uint32_t>(block_size) : 1024u;
      if (max_frames < 1024u)
         max_frames = 1024u;
      if (!clap->activate(clap, sr, 0, max_frames))
         return false;
      if (clap->start_processing)
         clap->start_processing(clap);
      active = true;
      return true;
   }

   void deactivate() {
      if (!plugin || !clap || !active)
         return;
      if (clap->stop_processing)
         clap->stop_processing(clap);
      clap->deactivate(clap);
      active = false;
   }

   double normalize(const ParamEntry &p, double raw) const {
      const double span = p.max_value - p.min_value;
      if (!(span > 0.0))
         return 0.0;
      double n = (raw - p.min_value) / span;
      if (!(n >= 0.0))
         return 0.0;
      if (n > 1.0)
         return 1.0;
      return n;
   }

   float get_parameter(int32_t index) const {
      if (!plugin || !clap || !params || index < 0 ||
          static_cast<size_t>(index) >= param_cache.size())
         return 0.0f;
      const ParamEntry &p = param_cache[static_cast<size_t>(index)];
      double raw = p.default_value;
      if (!params->get_value(clap, p.id, &raw))
         return 0.0f;
      return static_cast<float>(normalize(p, raw));
   }

   void set_parameter(int32_t index, float value) {
      if (!plugin || !clap || !params || index < 0 ||
          static_cast<size_t>(index) >= param_cache.size())
         return;
      const ParamEntry &p = param_cache[static_cast<size_t>(index)];
      double n = std::isfinite(value) ? static_cast<double>(value) : 0.0;
      n = std::clamp(n, 0.0, 1.0);
      const double raw = p.min_value + n * (p.max_value - p.min_value);
      /* gui_set_value() clamps/quantizes and applies the value under the
       * plugin lock, switching the engine synchronously when index 0 changes. */
      plugin->gui_set_value(p.id, raw);
      if (static_cast<size_t>(index) < last_norm.size())
         last_norm[static_cast<size_t>(index)] = get_parameter(index);
   }

   intptr_t get_param_display(int32_t index, void *ptr) {
      if (!ptr)
         return 0;
      char *dst = static_cast<char *>(ptr);
      dst[0] = '\0';
      if (!plugin || !clap || !params || index < 0 ||
          static_cast<size_t>(index) >= param_cache.size())
         return 0;
      const ParamEntry &p = param_cache[static_cast<size_t>(index)];
      double raw = p.default_value;
      if (!params->get_value(clap, p.id, &raw))
         raw = p.default_value;
      char text[64];
      text[0] = '\0';
      if (!params->value_to_text || !params->value_to_text(clap, p.id, raw, text, sizeof(text)))
         std::snprintf(text, sizeof(text), "%.6g", raw);
      copy_text<24>(dst, text);
      return 0;
   }

   intptr_t get_chunk(void *ptr) {
      if (!ptr || !plugin || !clap || !state || !state->save)
         return 0;
      OutStream os;
      clap_ostream_t stream;
      stream.ctx = &os;
      stream.write = &out_stream_write;
      if (!state->save(clap, &stream) || os.data.empty())
         return 0;
      chunk = std::move(os.data);
      *static_cast<void **>(ptr) = chunk.data();
      return static_cast<intptr_t>(chunk.size());
   }

   bool set_chunk(const void *ptr, size_t size) {
      if (!ptr || size == 0 || !plugin || !clap || !state || !state->load)
         return false;
      InStream is{static_cast<const char *>(ptr), size, 0};
      clap_istream_t stream;
      stream.ctx = &is;
      stream.read = &in_stream_read;
      bool ok = state->load(clap, &stream);
      if (ok)
         remember_parameters();
      return ok;
   }

   void process_replacing_impl(float **inputs, float **outputs, int32_t frames) {
      if (!plugin || !clap || frames <= 0)
         return;
      if (!outputs || !outputs[0])
         return;
      float *out0 = outputs[0];
      float *out1 = outputs[1] ? outputs[1] : outputs[0];
      if (!inputs || !inputs[0]) {
         for (int32_t i = 0; i < frames; ++i) {
            out0[i] = 0.0f;
            out1[i] = 0.0f;
         }
         return;
      }
      if (!active && !activate()) {
         for (int32_t i = 0; i < frames; ++i) {
            out0[i] = 0.0f;
            out1[i] = 0.0f;
         }
         return;
      }
      float *in0 = inputs[0];
      float *in1 = inputs[1] ? inputs[1] : inputs[0];
      float *in_ptrs[2] = {in0, in1};
      float *out_ptrs[2] = {out0, out1};
      clap_audio_buffer_t in_buf;
      clap_audio_buffer_t out_buf;
      std::memset(&in_buf, 0, sizeof(in_buf));
      std::memset(&out_buf, 0, sizeof(out_buf));
      in_buf.data32 = in_ptrs;
      in_buf.channel_count = 2;
      out_buf.data32 = out_ptrs;
      out_buf.channel_count = 2;
      clap_process_t proc;
      std::memset(&proc, 0, sizeof(proc));
      proc.frames_count = static_cast<uint32_t>(frames);
      proc.audio_inputs = &in_buf;
      proc.audio_inputs_count = 1;
      proc.audio_outputs = &out_buf;
      proc.audio_outputs_count = 1;
      clap->process(clap, &proc);
   }

   void update_rect_from_gui() {
      uint32_t w = 0, h = 0;
      if (plugin && clap && gui && gui_open && gui->get_size && gui->get_size(clap, &w, &h)) {
         /* got scaled size from the GUI */
      } else if (!srs::gui_preferred_size_for_window_win32(parent_hwnd, &w, &h)) {
         w = srs::kGuiWidth;
         h = srs::kGuiHeight;
      }
      if (w < 1)
         w = 1;
      if (h < 1)
         h = 1;
      if (w > 0x7fff)
         w = 0x7fff;
      if (h > 0x7fff)
         h = 0x7fff;
      rect.left = 0;
      rect.top = 0;
      rect.right = static_cast<int16_t>(w);
      rect.bottom = static_cast<int16_t>(h);
   }

   bool update_rect_and_notify() {
      const int16_t old_right = rect.right;
      const int16_t old_bottom = rect.bottom;
      update_rect_from_gui();
      if (rect.right == old_right && rect.bottom == old_bottom)
         return false;
      if (audio_master)
         audio_master(&effect, audioMasterSizeWindow, static_cast<int32_t>(rect.right),
                      static_cast<intptr_t>(rect.bottom), nullptr, 0.0f);
      return true;
   }

   bool editor_open(void *hwnd) {
      if (!plugin || !clap || !gui || !hwnd)
         return false;
      if (gui_open)
         return true;
      if (!gui->create || !gui->set_parent || !gui->show)
         return false;
      if (!gui->create(clap, CLAP_WINDOW_API_WIN32, false))
         return false;
      parent_hwnd = hwnd;
      clap_window_t window;
      std::memset(&window, 0, sizeof(window));
      window.api = CLAP_WINDOW_API_WIN32;
      window.win32 = static_cast<clap_hwnd>(hwnd);
      if (!gui->set_parent(clap, &window)) {
         if (gui->destroy)
            gui->destroy(clap);
         parent_hwnd = nullptr;
         return false;
      }
      if (!gui->show(clap)) {
         if (gui->destroy)
            gui->destroy(clap);
         parent_hwnd = nullptr;
         return false;
      }
      gui_open = true;
      update_rect_from_gui();
      return true;
   }

   void editor_close() {
      if (gui_open && plugin && clap && gui && gui->destroy)
         gui->destroy(clap);
      gui_open = false;
      parent_hwnd = nullptr;
   }

   void idle() {
      if (!plugin || !clap)
         return;
      if (clap->on_main_thread)
         clap->on_main_thread(clap);
      if (gui_open)
         update_rect_and_notify();
      /* Notify the VST2 host when the embedded editor changed parameters. */
      if (!gui_open || !audio_master)
         return;
      for (size_t i = 0; i < param_cache.size() && i < last_norm.size(); ++i) {
         float cur = get_parameter(static_cast<int32_t>(i));
         if (std::fabs(cur - last_norm[i]) > 1e-6f) {
            last_norm[i] = cur;
            audio_master(&effect, audioMasterAutomate, static_cast<int32_t>(i), 0, nullptr, cur);
         }
      }
   }
};

Vst2Plugin *from_effect(AEffect *effect) {
   return (effect && effect->magic == kEffectMagic)
              ? static_cast<Vst2Plugin *>(effect->object)
              : nullptr;
}

intptr_t SRS_VST2_CALL dispatcher_cb(AEffect *effect, int32_t opcode, int32_t index, intptr_t value,
                                     void *ptr, float opt) {
   Vst2Plugin *v = from_effect(effect);
   if (!v)
      return 0;
   switch (opcode) {
   case effOpen:
      return v->open() ? 0 : 0;
   case effClose:
      v->close();
      return 1;
   case effSetProgram:
      v->program = 0;
      return 0;
   case effGetProgram:
      return v->program;
   case effSetProgramName:
      return 0;
   case effGetProgramName:
      copy_text<32>(static_cast<char *>(ptr), "Default");
      return 0;
   case effGetProgramNameIndexed:
      if (index == 0) {
         copy_text<32>(static_cast<char *>(ptr), "Default");
         return 1;
      }
      return 0;
   case effGetParamLabel:
      if (ptr && index >= 0 && static_cast<size_t>(index) < v->param_cache.size()) {
         copy_text<8>(static_cast<char *>(ptr),
                      v->param_cache[static_cast<size_t>(index)].unit.c_str());
         return 0;
      }
      return 0;
   case effGetParamDisplay:
      return v->get_param_display(index, ptr);
   case effGetParamName:
      if (ptr && index >= 0 && static_cast<size_t>(index) < v->param_cache.size()) {
         copy_text<16>(static_cast<char *>(ptr),
                       v->param_cache[static_cast<size_t>(index)].name.c_str());
         return 0;
      }
      return 0;
   case effSetSampleRate:
      if (opt > 0.0f && static_cast<double>(opt) != v->sample_rate) {
         v->sample_rate = static_cast<double>(opt);
         if (v->active) {
            v->deactivate();
            v->activate();
         }
      }
      return 0;
   case effSetBlockSize:
      if (value > 0)
         v->block_size = static_cast<int32_t>(value);
      return 0;
   case effMainsChanged:
      if (value)
         v->activate();
      else
         v->deactivate();
      return 0;
   case effEditGetRect:
      if (ptr) {
         v->update_rect_from_gui();
         *static_cast<ERect **>(ptr) = &v->rect;
         return 1;
      }
      return 0;
   case effEditOpen:
      return v->editor_open(ptr) ? 1 : 0;
   case effEditClose:
      v->editor_close();
      return 1;
   case effEditIdle:
      v->idle();
      return 0;
   case effIdentify:
      return 'NvEf'; /* VST 2.x identification */
   case effGetChunk:
      return v->get_chunk(ptr);
   case effSetChunk:
      return (value > 0 && v->set_chunk(ptr, static_cast<size_t>(value))) ? 1 : 0;
   case effProcessEvents:
      return 0;
   case effCanBeAutomated:
      return (index >= 0 && static_cast<size_t>(index) < v->param_cache.size()) ? 1 : 0;
   case effString2Parameter:
      return 0;
   case effGetPlugCategory:
      return kPlugCategEffect;
   case effGetEffectName:
      if (ptr && v->clap && v->clap->desc)
         copy_text<32>(static_cast<char *>(ptr), v->clap->desc->name);
      return 1;
   case effGetErrorText:
      if (ptr)
         static_cast<char *>(ptr)[0] = '\0';
      return 0;
   case effGetVendorString:
      if (ptr && v->clap && v->clap->desc)
         copy_text<32>(static_cast<char *>(ptr), v->clap->desc->vendor);
      return 1;
   case effGetProductString:
      if (ptr && v->clap && v->clap->desc)
         copy_text<32>(static_cast<char *>(ptr), v->clap->desc->name);
      return 1;
   case effGetVendorVersion:
      return kVersion;
   case effCanDo:
      if (ptr) {
         const char *what = static_cast<const char *>(ptr);
         if (std::strcmp(what, "startStopProcess") == 0)
            return 1;
         if (std::strcmp(what, "receiveVstEvents") == 0 ||
             std::strcmp(what, "receiveVstMidiEvent") == 0 ||
             std::strcmp(what, "sendVstEvents") == 0 ||
             std::strcmp(what, "sendVstMidiEvent") == 0 ||
             std::strcmp(what, "receiveVstTimeInfo") == 0)
            return 0;
      }
      return 0;
   case effGetTailSize:
      return 0;
   case effIdle:
      v->idle();
      return 0;
   case effGetParameterProperties:
      if (ptr && index >= 0 && static_cast<size_t>(index) < v->param_cache.size()) {
         const ParamEntry &p = v->param_cache[static_cast<size_t>(index)];
         VstParameterProperties *props = static_cast<VstParameterProperties *>(ptr);
         std::memset(props, 0, sizeof(*props));
         const bool is_enum = (p.flags & CLAP_PARAM_IS_ENUM) != 0;
         const bool is_stepped = (p.flags & CLAP_PARAM_IS_STEPPED) != 0;
         if (is_enum) {
            props->flags |= kVstParameterUsesIntegerMinMax | kVstParameterUsesIntStep;
            props->minInteger = static_cast<int32_t>(std::lround(p.min_value));
            props->maxInteger = static_cast<int32_t>(std::lround(p.max_value));
            props->stepInteger = 1;
            props->largeStepInteger = 1;
         } else if (is_stepped) {
            props->flags |= kVstParameterIsSwitch | kVstParameterUsesIntegerMinMax;
            props->minInteger = 0;
            props->maxInteger = 1;
            props->stepInteger = 1;
            props->largeStepInteger = 1;
         }
         copy_text<8>(props->shortLabel, p.name.c_str());
         return 1;
      }
      return 0;
   case effGetVstVersion:
      return kVstVersion;
   case effStartProcess:
      if (v->plugin && v->clap && v->clap->start_processing)
         v->clap->start_processing(v->clap);
      return 0;
   case effStopProcess:
      if (v->plugin && v->clap && v->clap->stop_processing)
         v->clap->stop_processing(v->clap);
      return 0;
   case effSetTotalSampleToProcess:
   case effSetProcessPrecision:
   case effSetBypass:
   case effSetEditKnobMode:
   case effBeginSetProgram:
   case effEndSetProgram:
   default:
      return 0;
   }
}

float SRS_VST2_CALL get_parameter_cb(AEffect *effect, int32_t index) {
   Vst2Plugin *v = from_effect(effect);
   return v ? v->get_parameter(index) : 0.0f;
}

void SRS_VST2_CALL set_parameter_cb(AEffect *effect, int32_t index, float value) {
   Vst2Plugin *v = from_effect(effect);
   if (v)
      v->set_parameter(index, value);
}

void SRS_VST2_CALL process_replacing_cb(AEffect *effect, float **inputs, float **outputs,
                                        int32_t sample_frames) {
   Vst2Plugin *v = from_effect(effect);
   if (v)
      v->process_replacing_impl(inputs, outputs, sample_frames);
}

void SRS_VST2_CALL process_cb(AEffect *effect, float **inputs, float **outputs,
                              int32_t sample_frames) {
   Vst2Plugin *v = from_effect(effect);
   if (!v || sample_frames <= 0 || !outputs || !outputs[0])
      return;
   const size_t n = static_cast<size_t>(sample_frames);
   v->legacy_l.resize(n);
   v->legacy_r.resize(n);
   float *tmp[2] = {v->legacy_l.data(), v->legacy_r.data()};
   v->process_replacing_impl(inputs, tmp, sample_frames);
   float *out0 = outputs[0];
   float *out1 = outputs[1] ? outputs[1] : outputs[0];
   for (size_t i = 0; i < n; ++i) {
      out0[i] += v->legacy_l[i];
      out1[i] += v->legacy_r[i];
   }
}

void SRS_VST2_CALL process_double_replacing_cb(AEffect *effect, double **inputs, double **outputs,
                                               int32_t sample_frames) {
   Vst2Plugin *v = from_effect(effect);
   if (!v || sample_frames <= 0 || !outputs || !outputs[0])
      return;
   const size_t n = static_cast<size_t>(sample_frames);
   v->dbl_in_l.resize(n);
   v->dbl_in_r.resize(n);
   v->dbl_out_l.resize(n);
   v->dbl_out_r.resize(n);
   if (inputs && inputs[0]) {
      double *in0 = inputs[0];
      double *in1 = inputs[1] ? inputs[1] : inputs[0];
      for (size_t i = 0; i < n; ++i) {
         v->dbl_in_l[i] = static_cast<float>(in0[i]);
         v->dbl_in_r[i] = static_cast<float>(in1[i]);
      }
   } else {
      std::fill(v->dbl_in_l.begin(), v->dbl_in_l.end(), 0.0f);
      std::fill(v->dbl_in_r.begin(), v->dbl_in_r.end(), 0.0f);
   }
   float *in_ptrs[2] = {v->dbl_in_l.data(), v->dbl_in_r.data()};
   float *out_ptrs[2] = {v->dbl_out_l.data(), v->dbl_out_r.data()};
   v->process_replacing_impl(in_ptrs, out_ptrs, sample_frames);
   double *out0 = outputs[0];
   double *out1 = outputs[1] ? outputs[1] : outputs[0];
   for (size_t i = 0; i < n; ++i) {
      out0[i] = static_cast<double>(v->dbl_out_l[i]);
      out1[i] = static_cast<double>(v->dbl_out_r[i]);
   }
}

} // namespace

extern "C" AEffect *VSTPluginMain(audioMasterCallback audioMaster) {
   Vst2Plugin *v = new Vst2Plugin();
   if (!v->open()) {
      delete v;
      return nullptr;
   }

   AEffect *effect = &v->effect;
   std::memset(effect, 0, sizeof(*effect));
   effect->magic = kEffectMagic;
   effect->dispatcher = &dispatcher_cb;
   effect->process = &process_cb;
   effect->setParameter = &set_parameter_cb;
   effect->getParameter = &get_parameter_cb;
   effect->numPrograms = 1;
   effect->numParams = static_cast<int32_t>(v->param_cache.size());
   effect->numInputs = 2;
   effect->numOutputs = 2;
   effect->flags = effFlagsHasEditor | effFlagsCanReplacing | effFlagsProgramChunks |
                   effFlagsCanDoubleReplacing;
   effect->ioRatio = 1.0f;
   effect->object = v;
   effect->uniqueID = static_cast<int32_t>(kUniqueId);
   effect->version = kVersion;
   effect->processReplacing = &process_replacing_cb;
   effect->processDoubleReplacing = &process_double_replacing_cb;
   v->audio_master = audioMaster;

   if (audioMaster)
      audioMaster(effect, audioMasterVersion, 0, 0, nullptr, 0.0f);
   return effect;
}
