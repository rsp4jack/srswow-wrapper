/*
 * vst2_probe.exe - test host for SRSWOW VST2 wrapper (SRSWOW-Wrapper.dll).
 *
 * Commands:
 *   --plugin <dll> --list
 *   --plugin <dll> --process --in <wav> --out <wav> [--engine N] [--rate N]
 *            [--block N] [--set name=value]... [--state-in file]
 *            [--state-out file] [--in-place]
 *   --plugin <dll> --selftest
 */
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "engine_tables.h"
#include "vst2_abi.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace srs;

static constexpr int kProbeTotalParams = 84;
static constexpr int kProbeGuiWidth = 720;
static constexpr int kProbeGuiHeight = 800;

static int g_failures = 0;
static bool g_verbose = false;

static void check(bool cond, const char *fmt, ...) {
   va_list ap;
   va_start(ap, fmt);
   std::fprintf(cond ? stdout : stderr, "%s: ", cond ? "ok" : "FAIL");
   std::vfprintf(cond ? stdout : stderr, fmt, ap);
   std::fputc('\n', cond ? stdout : stderr);
   va_end(ap);
   if (!cond)
      ++g_failures;
}

/* ------------------------------------------------------------------ */
/* DLL / AEffect plumbing                                             */
/* ------------------------------------------------------------------ */

typedef AEffect *(SRS_VST2_CALL *Vst2EntryProc)(audioMasterCallback);

static intptr_t SRS_VST2_CALL host_callback(AEffect *effect, int32_t opcode, int32_t index,
                                            intptr_t value, void *ptr, float opt) {
   (void)effect;
   (void)index;
   (void)value;
   (void)ptr;
   (void)opt;
   switch (opcode) {
   case audioMasterVersion:
      return kVstVersion;
   case audioMasterGetCurrentProcessLevel:
      return 2;
   case audioMasterCanDo:
      return 0;
   default:
      return 0;
   }
}

static intptr_t disp(AEffect *eff, int32_t opcode, int32_t index = 0, intptr_t value = 0,
                     void *ptr = nullptr, float opt = 0.0f) {
   return eff && eff->dispatcher ? eff->dispatcher(eff, opcode, index, value, ptr, opt) : 0;
}

static void set_param_raw(AEffect *eff, int32_t index, float norm) {
   if (eff && eff->setParameter)
      eff->setParameter(eff, index, norm);
}
static float get_param_norm(AEffect *eff, int32_t index) {
   return (eff && eff->getParameter) ? eff->getParameter(eff, index) : 0.0f;
}

static bool get_chunk(AEffect *eff, std::vector<char> *out) {
   void *p = nullptr;
   intptr_t n = disp(eff, effGetChunk, 0, 0, &p, 0.0f);
   if (!p || n <= 0)
      return false;
   out->assign(static_cast<const char *>(p), static_cast<const char *>(p) + n);
   return true;
}

static bool set_chunk(AEffect *eff, const std::vector<char> &data) {
   if (data.empty())
      return false;
   return disp(eff, effSetChunk, 0, static_cast<intptr_t>(data.size()),
               const_cast<char *>(data.data()), 0.0f) != 0;
}

struct Vst2Instance {
   HMODULE module = nullptr;
   AEffect *effect = nullptr;

   bool load(const char *utf8_path) {
      wchar_t wide[MAX_PATH * 4];
      int n = MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, wide, MAX_PATH * 4);
      if (n <= 0)
         return false;
      module = LoadLibraryW(wide);
      if (!module) {
         std::fprintf(stderr, "LoadLibrary(%s) failed: %lu\n", utf8_path, GetLastError());
         return false;
      }
      Vst2EntryProc entry =
          reinterpret_cast<Vst2EntryProc>(reinterpret_cast<void *>(GetProcAddress(module, "VSTPluginMain")));
      if (!entry)
         entry = reinterpret_cast<Vst2EntryProc>(reinterpret_cast<void *>(GetProcAddress(module, "main")));
      if (!entry) {
         std::fprintf(stderr, "GetProcAddress(VSTPluginMain/main) failed\n");
         return false;
      }
      effect = entry(&host_callback);
      if (!effect) {
         std::fprintf(stderr, "VSTPluginMain returned null\n");
         return false;
      }
      disp(effect, effOpen);
      return true;
   }

   void close() {
      if (effect) {
         disp(effect, effClose);
         effect = nullptr;
      }
      if (module) {
         FreeLibrary(module);
         module = nullptr;
      }
   }
};

/* ------------------------------------------------------------------ */
/* Engine tables helpers                                              */
/* ------------------------------------------------------------------ */

static int engine_index_from_arg(const char *s) {
   if (!s)
      return -1;
   char *end = nullptr;
   long v = std::strtol(s, &end, 10);
   if (end && *end == '\0' && end != s) {
      return (v >= 0 && v < ENGINE_COUNT && engine_available(static_cast<int>(v)))
                 ? static_cast<int>(v)
                 : -1;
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

static int vst2_param_index(int engine, const std::string &name) {
   if (name == "Engine" || name == "engine" || name == "Engine (choice)")
      return 0;
   for (int e = 0; e < ENGINE_COUNT; ++e) {
      if (engine >= 0 && e != engine)
         continue;
      const EngineDef *ed = engine_def(e);
      if (!ed)
         continue;
      for (int i = 0; i < ed->param_count; ++i) {
         const ParamDef *pd = param_def(e, i);
         if (pd && (name == pd->clap_name || name == pd->display_name)) {
            int idx = 1;
            for (int k = 0; k < e; ++k)
               idx += engine_def(k)->param_count;
            return idx + i;
         }
      }
   }
   return -1;
}

static bool param_range_by_index(int index, double *min_value, double *max_value) {
   if (index < 0 || index >= kProbeTotalParams)
      return false;
   if (index == 0) {
      *min_value = 0.0;
      *max_value = static_cast<double>(last_available_engine());
      return true;
   }
   int idx = index - 1;
   for (int e = 0; e < ENGINE_COUNT; ++e) {
      const EngineDef *ed = engine_def(e);
      if (idx < ed->param_count) {
         const ParamDef *pd = param_def(e, idx);
         if (!pd)
            return false;
         *min_value = pd->min_value;
         *max_value = pd->max_value;
         return true;
      }
      idx -= ed->param_count;
   }
   return false;
}

/* ------------------------------------------------------------------ */
/* WAV I/O                                                            */
/* ------------------------------------------------------------------ */

struct WavData {
   int sample_rate = 0;
   int channels = 0;
   std::vector<float> samples;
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
   if (data_off < 0 || channels < 1 || rate < 1 || (fmt != 1 && fmt != 3)) {
      std::fprintf(stderr, "%s: unsupported WAV header\n", path);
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
/* Commands                                                           */
/* ------------------------------------------------------------------ */

static bool cmd_list(Vst2Instance &inst) {
   AEffect *eff = inst.effect;
   char name[64] = {};
   disp(eff, effGetEffectName, 0, 0, name);
   std::printf("effect: %s\n", name);
   int32_t count = eff->numParams;
   for (int32_t i = 0; i < count; ++i) {
      char pname[64] = {}, label[32] = {}, display[64] = {};
      disp(eff, effGetParamName, i, 0, pname);
      disp(eff, effGetParamLabel, i, 0, label);
      disp(eff, effGetParamDisplay, i, 0, display);
      std::printf("%d\t%s\t[%s]\t%s\t%.6f\n", i, pname, label, display,
                  get_param_norm(eff, i));
   }
   return true;
}

struct ProcessOptions {
   const char *plugin_path = nullptr;
   const char *in_path = nullptr;
   const char *out_path = nullptr;
   const char *state_in = nullptr;
   const char *state_out = nullptr;
   int engine = -1;
   int rate = 0;
   int32_t block = 1024;
   bool in_place = false;
   std::vector<std::pair<std::string, std::string>> set_args;
};

static bool render_audio(Vst2Instance &inst, const std::vector<float> &input, int frames, int rate,
                         int32_t block, bool in_place, std::vector<float> *output) {
   AEffect *eff = inst.effect;
   output->assign(static_cast<size_t>(frames) * 2, 0.0f);
   std::vector<float> in_l(static_cast<size_t>(block)), in_r(static_cast<size_t>(block));
   std::vector<float> out_l(static_cast<size_t>(block)), out_r(static_cast<size_t>(block));
   for (int off = 0; off < frames; off += block) {
      int32_t n = frames - off;
      if (n > block)
         n = block;
      for (int32_t i = 0; i < n; ++i) {
         in_l[static_cast<size_t>(i)] = input[static_cast<size_t>(2 * (off + i))];
         in_r[static_cast<size_t>(i)] = input[static_cast<size_t>(2 * (off + i) + 1)];
      }
      float *in_ptrs[2] = {in_l.data(), in_r.data()};
      float *out_ptrs[2];
      if (in_place) {
         out_ptrs[0] = in_l.data();
         out_ptrs[1] = in_r.data();
      } else {
         out_ptrs[0] = out_l.data();
         out_ptrs[1] = out_r.data();
      }
      if (!eff->processReplacing) {
         check(false, "processReplacing is null");
         return false;
      }
      eff->processReplacing(eff, in_ptrs, out_ptrs, n);
      const float *rl = out_ptrs[0];
      const float *rr = out_ptrs[1];
      for (int32_t i = 0; i < n; ++i) {
         (*output)[static_cast<size_t>(2 * (off + i))] = rl[i];
         (*output)[static_cast<size_t>(2 * (off + i) + 1)] = rr[i];
      }
   }
   return true;
}

static bool cmd_process(const ProcessOptions &opt) {
   Vst2Instance inst;
   if (!inst.load(opt.plugin_path))
      return false;
   AEffect *eff = inst.effect;

   bool ok = true;
   WavData wav;
   if (!read_wav(opt.in_path, &wav)) {
      inst.close();
      return false;
   }
   std::vector<float> input;
   to_stereo(wav, &input);
   int frames = static_cast<int>(input.size() / 2);
   int rate = opt.rate > 0 ? opt.rate : wav.sample_rate;
   int32_t block = opt.block > 0 ? opt.block : 1024;

   disp(eff, effSetSampleRate, 0, 0, nullptr, static_cast<float>(rate));
   disp(eff, effSetBlockSize, 0, static_cast<intptr_t>(block), nullptr, 0.0f);

   std::vector<char> chunk;
   bool have_state = false;
   if (opt.state_in) {
      FILE *f = std::fopen(opt.state_in, "rb");
      if (!f) {
         check(false, "cannot open state file %s", opt.state_in);
         inst.close();
         return false;
      }
      std::fseek(f, 0, SEEK_END);
      long len = std::ftell(f);
      std::fseek(f, 0, SEEK_SET);
      chunk.resize(static_cast<size_t>(len > 0 ? len : 0));
      if (len > 0)
         std::fread(chunk.data(), 1, chunk.size(), f);
      std::fclose(f);
      have_state = true;
   } else if (opt.engine >= 0) {
      char buf[128];
      std::snprintf(buf, sizeof(buf), "srswow-wrapper-state=1\nengine=%d\n", opt.engine);
      chunk.assign(buf, buf + std::strlen(buf));
      have_state = true;
   }
   if (have_state && !set_chunk(eff, chunk)) {
      check(false, "effSetChunk failed");
      inst.close();
      return false;
   }

   for (const auto &kv : opt.set_args) {
      int index = vst2_param_index(opt.engine, kv.first);
      if (index < 0) {
         check(false, "unknown parameter '%s'", kv.first.c_str());
         ok = false;
         break;
      }
      double raw = std::strtod(kv.second.c_str(), nullptr);
      if (index == 0) {
         int e = engine_index_from_arg(kv.second.c_str());
         if (e < 0) {
            check(false, "invalid engine value '%s'", kv.second.c_str());
            ok = false;
            break;
         }
         raw = static_cast<double>(e);
      }
      double lo = 0.0, hi = 1.0;
      if (!param_range_by_index(index, &lo, &hi) || !(hi > lo)) {
         check(false, "cannot map parameter index %d", index);
         ok = false;
         break;
      }
      float norm = static_cast<float>((raw - lo) / (hi - lo));
      set_param_raw(eff, index, norm);
   }

   std::vector<float> output;
   if (ok) {
      disp(eff, effMainsChanged, 0, 1, nullptr, 0.0f);
      ok = render_audio(inst, input, frames, rate, block, opt.in_place, &output);
      disp(eff, effMainsChanged, 0, 0, nullptr, 0.0f);
   }

   if (ok && opt.out_path) {
      if (!write_wav_float(opt.out_path, rate, 2, output)) {
         check(false, "cannot write %s", opt.out_path);
         ok = false;
      } else {
         double peak = 0.0, energy = 0.0;
         for (float s : output) {
            peak = std::fmax(peak, std::fabs(s));
            energy += static_cast<double>(s) * s;
         }
         std::fprintf(stderr, "processed %d frames at %d Hz, peak=%.6f rms=%.6f\n", frames, rate,
                      peak, output.empty() ? 0.0 : std::sqrt(energy / output.size()));
      }
   }

   if (ok && opt.state_out) {
      std::vector<char> out_chunk;
      if (!get_chunk(eff, &out_chunk)) {
         check(false, "effGetChunk failed");
         ok = false;
      } else {
         FILE *f = std::fopen(opt.state_out, "wb");
         if (!f) {
            check(false, "cannot write state file %s", opt.state_out);
            ok = false;
         } else {
            std::fwrite(out_chunk.data(), 1, out_chunk.size(), f);
            std::fclose(f);
         }
      }
   }

   inst.close();
   return ok && g_failures == 0;
}

static std::vector<float> make_sine(int frames, int rate) {
   std::vector<float> out(static_cast<size_t>(frames) * 2);
   for (int i = 0; i < frames; ++i) {
      double t = static_cast<double>(i) / static_cast<double>(rate);
      out[static_cast<size_t>(2 * i)] = static_cast<float>(0.5 * std::sin(2.0 * 3.14159265358979 * 440.0 * t));
      out[static_cast<size_t>(2 * i + 1)] =
          static_cast<float>(0.4 * std::sin(2.0 * 3.14159265358979 * 660.0 * t));
   }
   return out;
}

static bool render_fresh_instance(const char *plugin_path, const std::vector<float> &input,
                                  int rate, int32_t block, int mode, std::vector<float> *out) {
   /* mode: 0 = processReplacing, 1 = processDoubleReplacing, 2 = legacy process */
   Vst2Instance inst;
   if (!inst.load(plugin_path))
      return false;
   AEffect *eff = inst.effect;
   disp(eff, effSetSampleRate, 0, 0, nullptr, static_cast<float>(rate));
   disp(eff, effSetBlockSize, 0, static_cast<intptr_t>(block), nullptr, 0.0f);
   disp(eff, effMainsChanged, 0, 1, nullptr, 0.0f);
   int frames = static_cast<int>(input.size() / 2);
   out->assign(static_cast<size_t>(frames) * 2, 0.0f);
   std::vector<float> in_l(static_cast<size_t>(block)), in_r(static_cast<size_t>(block));
   std::vector<float> out_l(static_cast<size_t>(block)), out_r(static_cast<size_t>(block));
   std::vector<double> din_l(static_cast<size_t>(block)), din_r(static_cast<size_t>(block));
   std::vector<double> dout_l(static_cast<size_t>(block)), dout_r(static_cast<size_t>(block));
   for (int off = 0; off < frames; off += block) {
      int32_t n = frames - off;
      if (n > block)
         n = block;
      for (int32_t i = 0; i < n; ++i) {
         float l = input[static_cast<size_t>(2 * (off + i))];
         float r = input[static_cast<size_t>(2 * (off + i) + 1)];
         in_l[static_cast<size_t>(i)] = l;
         in_r[static_cast<size_t>(i)] = r;
         din_l[static_cast<size_t>(i)] = l;
         din_r[static_cast<size_t>(i)] = r;
         out_l[static_cast<size_t>(i)] = 0.0f;
         out_r[static_cast<size_t>(i)] = 0.0f;
         dout_l[static_cast<size_t>(i)] = 0.0;
         dout_r[static_cast<size_t>(i)] = 0.0;
      }
      float *in_ptrs[2] = {in_l.data(), in_r.data()};
      float *out_ptrs[2] = {out_l.data(), out_r.data()};
      double *din_ptrs[2] = {din_l.data(), din_r.data()};
      double *dout_ptrs[2] = {dout_l.data(), dout_r.data()};
      if (mode == 0) {
         eff->processReplacing(eff, in_ptrs, out_ptrs, n);
      } else if (mode == 1) {
         eff->processDoubleReplacing(eff, din_ptrs, dout_ptrs, n);
      } else {
         eff->process(eff, in_ptrs, out_ptrs, n);
      }
      for (int32_t i = 0; i < n; ++i) {
         float l = mode == 1 ? static_cast<float>(dout_l[static_cast<size_t>(i)])
                             : out_l[static_cast<size_t>(i)];
         float r = mode == 1 ? static_cast<float>(dout_r[static_cast<size_t>(i)])
                             : out_r[static_cast<size_t>(i)];
         (*out)[static_cast<size_t>(2 * (off + i))] = l;
         (*out)[static_cast<size_t>(2 * (off + i) + 1)] = r;
      }
   }
   disp(eff, effMainsChanged, 0, 0, nullptr, 0.0f);
   inst.close();
   return true;
}

static bool cmd_selftest(const char *plugin_path) {
   Vst2Instance inst;
   if (!inst.load(plugin_path))
      return false;
   AEffect *eff = inst.effect;

   check(eff->magic == kEffectMagic, "magic = 0x%x", static_cast<unsigned>(eff->magic));
   check(eff->numParams == kProbeTotalParams, "numParams = %d", eff->numParams);
   check(eff->numInputs == 2 && eff->numOutputs == 2, "io = %d/%d", eff->numInputs,
         eff->numOutputs);
   check((eff->flags & effFlagsHasEditor) && (eff->flags & effFlagsCanReplacing) &&
             (eff->flags & effFlagsProgramChunks) && (eff->flags & effFlagsCanDoubleReplacing),
         "flags = 0x%x", eff->flags);
   check(eff->uniqueID == 0x53525357, "uniqueID = 0x%x", static_cast<unsigned>(eff->uniqueID));
   check(eff->dispatcher && eff->setParameter && eff->getParameter && eff->processReplacing &&
             eff->processDoubleReplacing && eff->process,
         "callbacks present");

   char text[128] = {};
   disp(eff, effGetEffectName, 0, 0, text);
   check(text[0] != '\0', "effect name = %s", text);
   text[0] = '\0';
   disp(eff, effGetVendorString, 0, 0, text);
   check(text[0] != '\0', "vendor = %s", text);
   text[0] = '\0';
   disp(eff, effGetProductString, 0, 0, text);
   check(text[0] != '\0', "product = %s", text);
   check(disp(eff, effGetVendorVersion) > 0, "vendor version = %ld",
         static_cast<long>(disp(eff, effGetVendorVersion)));
   check(disp(eff, effGetVstVersion) == kVstVersion, "vst version = %ld",
         static_cast<long>(disp(eff, effGetVstVersion)));
   check(disp(eff, effGetPlugCategory) == kPlugCategEffect, "category = effect");
   disp(eff, effGetEffectName, 0, 0, text);
   const char *start_stop = "startStopProcess";
   check(disp(eff, effCanDo, 0, 0, const_cast<char *>(start_stop)) == 1, "canDo startStopProcess");
   check(disp(eff, effCanBeAutomated, 0) == 1, "param 0 automatable");
   check(disp(eff, effCanBeAutomated, eff->numParams) == 0, "out-of-range not automatable");

   bool params_ok = true;
   for (int32_t i = 0; i < eff->numParams; ++i) {
      char name[64] = {};
      char label[32] = {};
      char display[64] = {};
      disp(eff, effGetParamName, i, 0, name);
      disp(eff, effGetParamLabel, i, 0, label);
      disp(eff, effGetParamDisplay, i, 0, display);
      float norm = get_param_norm(eff, i);
      VstParameterProperties props;
      std::memset(&props, 0, sizeof(props));
      intptr_t have_props = disp(eff, effGetParameterProperties, i, 0, &props);
      if (!name[0] || !display[0] || !(norm >= 0.0f && norm <= 1.0f) || !have_props) {
         check(false, "param %d invalid: name='%s' display='%s' norm=%f props=%ld", i, name,
               display, norm, static_cast<long>(have_props));
         params_ok = false;
         break;
      }
   }
   check(params_ok, "all %d params have name/display/normalized value/properties",
         eff->numParams);

   /* Engine parameter: raw 3 -> normalized 1.0 with default available engines 0..3. */
   set_param_raw(eff, 0, 1.0f);
   std::vector<char> chunk;
   bool have_chunk = get_chunk(eff, &chunk);
   std::string chunk_str(have_chunk ? chunk.data() : "", have_chunk ? chunk.size() : 0);
   check(have_chunk && chunk_str.find("engine=3") != std::string::npos,
         "engine param 1.0 selects engine 3 (chunk %zu bytes)", chunk.size());
   set_param_raw(eff, 0, 0.0f);
   have_chunk = get_chunk(eff, &chunk);
   chunk_str.assign(have_chunk ? chunk.data() : "", have_chunk ? chunk.size() : 0);
   check(have_chunk && chunk_str.find("engine=0") != std::string::npos,
         "engine param 0.0 selects engine 0");

   /* Parameter roundtrip through the VST2 normalized value. */
   int gain_idx = vst2_param_index(0, "InputGain");
   check(gain_idx > 0, "found InputGain at index %d", gain_idx);
   if (gain_idx > 0) {
      double lo = 0.0, hi = 1.0;
      param_range_by_index(gain_idx, &lo, &hi);
      float want = static_cast<float>((0.25 - lo) / (hi - lo));
      set_param_raw(eff, gain_idx, want);
      float got = get_param_norm(eff, gain_idx);
      check(std::fabs(got - want) < 1e-4f, "set/get normalized %.6f -> %.6f", want, got);
      std::vector<char> c2;
      get_chunk(eff, &c2);
      std::string s2(c2.data(), c2.size());
      check(s2.find("=0.25\n") != std::string::npos, "state reflects InputGain=0.25");
   }

   /* State roundtrip. */
   std::vector<char> saved;
   bool saved_ok = get_chunk(eff, &saved);
   set_param_raw(eff, 0, 1.0f); /* switch to engine 3 */
   if (gain_idx > 0)
      set_param_raw(eff, gain_idx, 0.0f);
   std::vector<char> changed;
   get_chunk(eff, &changed);
   check(saved_ok && !changed.empty() && changed != saved, "state changed before reload");
   check(set_chunk(eff, saved), "effSetChunk accepted saved state");
   std::vector<char> restored;
   get_chunk(eff, &restored);
   check(restored == saved, "state chunk roundtrip identical (%zu bytes)", restored.size());
   float engine_after = get_param_norm(eff, 0);
   check(std::fabs(engine_after) < 1e-4f, "engine restored to 0 (norm=%.6f)", engine_after);

   /* Editor rect/open/close with a real (hidden) parent HWND. */
   ERect *rect = nullptr;
   intptr_t rect_ret = disp(eff, effEditGetRect, 0, 0, &rect);
   {
      bool rect_ok = rect_ret && rect && rect->left == 0 && rect->top == 0 &&
                     rect->right >= kProbeGuiWidth && rect->bottom >= kProbeGuiHeight &&
                     rect->right <= kProbeGuiWidth * 4 && rect->bottom <= kProbeGuiHeight * 4 &&
                     rect->bottom > 0 &&
                     std::fabs(static_cast<double>(rect->right) / static_cast<double>(rect->bottom) -
                               static_cast<double>(kProbeGuiWidth) /
                                   static_cast<double>(kProbeGuiHeight)) < 0.02;
      check(rect_ok, "edit rect = %dx%d", rect ? rect->right : 0, rect ? rect->bottom : 0);
   }
   HWND parent = CreateWindowExW(0, L"STATIC", L"vst2 probe", WS_POPUP, 0, 0, kProbeGuiWidth, kProbeGuiHeight,
                                 nullptr, nullptr, nullptr, nullptr);
   check(parent != nullptr, "created parent window");
   if (parent) {
      intptr_t open_ret = disp(eff, effEditOpen, 0, 0, parent);
      check(open_ret == 1, "effEditOpen returned %ld", static_cast<long>(open_ret));
      disp(eff, effEditIdle, 0, 0, nullptr);
      intptr_t close_ret = disp(eff, effEditClose, 0, 0, nullptr);
      check(close_ret == 1, "effEditClose returned %ld", static_cast<long>(close_ret));
      DestroyWindow(parent);
   }

   /* Audio: default WOW HD engine must load beside the DLL; float/double/legacy paths must agree. */
   std::vector<float> input = make_sine(4410, 44100);
   std::vector<float> out_float, out_double, out_legacy;
   bool r0 = render_fresh_instance(plugin_path, input, 44100, 512, 0, &out_float);
   bool r1 = render_fresh_instance(plugin_path, input, 44100, 512, 1, &out_double);
   bool r2 = render_fresh_instance(plugin_path, input, 44100, 512, 2, &out_legacy);
   check(r0 && r1 && r2, "rendered float/double/legacy instances");
   if (r0) {
      double peak = 0.0, diff = 0.0;
      bool finite = true;
      for (size_t i = 0; i < out_float.size(); ++i) {
         float y = out_float[i];
         finite = finite && std::isfinite(y);
         peak = std::fmax(peak, std::fabs(y));
         diff += std::fabs(static_cast<double>(y) - input[i]);
      }
      diff /= static_cast<double>(out_float.size() ? out_float.size() : 1);
      check(finite && peak > 0.02, "engine audio peak=%.6f", peak);
      check(diff > 1e-4, "engine output differs from dry input (mean diff %.6f)", diff);
   }
   if (r0 && r1) {
      double max_err = 0.0;
      for (size_t i = 0; i < out_float.size(); ++i)
         max_err = std::fmax(max_err, std::fabs(static_cast<double>(out_float[i]) - out_double[i]));
      check(max_err < 1e-5, "double path matches float path (max error %.9f)", max_err);
   }
   if (r0 && r2) {
      double max_err = 0.0;
      for (size_t i = 0; i < out_float.size(); ++i)
         max_err = std::fmax(max_err, std::fabs(static_cast<double>(out_float[i]) - out_legacy[i]));
      check(max_err < 1e-5, "legacy accumulate path matches replacing (max error %.9f)", max_err);
   }

   inst.close();
   return g_failures == 0;
}

int main(int argc, char **argv) {
   std::setvbuf(stdout, nullptr, _IONBF, 0);
   std::setvbuf(stderr, nullptr, _IONBF, 0);
   ProcessOptions opt;
   const char *command = nullptr;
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
         opt.plugin_path = need(a);
      else if (std::strcmp(a, "--list") == 0)
         command = "list";
      else if (std::strcmp(a, "--process") == 0)
         command = "process";
      else if (std::strcmp(a, "--selftest") == 0)
         command = "selftest";
      else if (std::strcmp(a, "--in") == 0)
         opt.in_path = need(a);
      else if (std::strcmp(a, "--out") == 0)
         opt.out_path = need(a);
      else if (std::strcmp(a, "--engine") == 0) {
         const char *val = need(a);
         opt.engine = engine_index_from_arg(val);
         if (opt.engine < 0) {
            std::fprintf(stderr, "invalid --engine: %s\n", val);
            return 2;
         }
      } else if (std::strcmp(a, "--rate") == 0)
         opt.rate = std::atoi(need(a));
      else if (std::strcmp(a, "--block") == 0)
         opt.block = std::max(1, std::atoi(need(a)));
      else if (std::strcmp(a, "--set") == 0) {
         const char *kv = need(a);
         const char *eq = std::strchr(kv, '=');
         if (!eq) {
            std::fprintf(stderr, "invalid --set '%s' (expected name=value)\n", kv);
            return 2;
         }
         opt.set_args.push_back(std::make_pair(std::string(kv, eq - kv), std::string(eq + 1)));
      } else if (std::strcmp(a, "--state-in") == 0)
         opt.state_in = need(a);
      else if (std::strcmp(a, "--state-out") == 0)
         opt.state_out = need(a);
      else if (std::strcmp(a, "--in-place") == 0)
         opt.in_place = true;
      else if (std::strcmp(a, "--verbose") == 0 || std::strcmp(a, "-v") == 0)
         g_verbose = true;
      else {
         std::fprintf(stderr, "unknown option: %s\n", a);
         return 2;
      }
   }
   (void)g_verbose;
   if (!opt.plugin_path || !command) {
      std::fprintf(stderr,
                   "usage: vst2_probe --plugin <dll> <--list|--process|--selftest> ...\n");
      return 2;
   }

   engine_tables_init();
   if (std::strcmp(command, "process") == 0)
      return cmd_process(opt) ? 0 : 1;
   if (std::strcmp(command, "selftest") == 0)
      return cmd_selftest(opt.plugin_path) ? 0 : 1;

   Vst2Instance inst;
   if (!inst.load(opt.plugin_path))
      return 1;
   bool ok = std::strcmp(command, "list") == 0 ? cmd_list(inst) : false;
   inst.close();
   return ok ? 0 : 1;
}
