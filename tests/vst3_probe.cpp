/*
 * vst3_probe.exe - minimal VST3 test host for SRSWOW-Wrapper.vst3.
 *
 * Commands:
 *   --plugin <path> --list
 *   --plugin <path> --process --in <wav> --out <wav> [--engine N|name]
 *            [--rate N] [--block N] [--set name=value]...
 *            [--state-in file] [--state-out file] [--in-place]
 *   --plugin <path> --selftest [--in <wav>]
 *   --plugin <path> --gui-test
 */
#include <windows.h>
#include <commctrl.h>

#include <pluginterfaces/base/ibstream.h>
#include <pluginterfaces/vst/ivstcomponent.h>
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <pluginterfaces/vst/ivstparameterchanges.h>
#include <pluginterfaces/vst/ivsthostapplication.h>
#include <pluginterfaces/gui/iplugview.h>

#include "engine_tables.h"
#include "srs_metadata.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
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

static bool same_iid(const TUID a, const FUID &b) {
   return FUnknownPrivate::iidEqual(a, b.toTUID());
}

static std::string utf16_to_utf8(const char16 *s, int max_len = 128) {
   std::string out;
   for (int i = 0; i < max_len && s[i]; ++i) {
      uint16_t c = static_cast<uint16_t>(s[i]);
      if (c < 0x80) {
         out.push_back(static_cast<char>(c));
      } else if (c < 0x800) {
         out.push_back(static_cast<char>(0xC0 | (c >> 6)));
         out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
      } else {
         out.push_back(static_cast<char>(0xE0 | (c >> 12)));
         out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
         out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
      }
   }
   return out;
}

static void ascii_to_utf16(const std::string &s, char16 *out, int cap) {
   int n = 0;
   for (size_t i = 0; i < s.size() && n < cap - 1; ++i)
      out[n++] = static_cast<char16>(static_cast<unsigned char>(s[i]));
   if (cap > 0)
      out[n] = 0;
}

/* ------------------------------------------------------------------ */
/* Minimal VST3 host objects                                          */
/* ------------------------------------------------------------------ */

struct ProbeHostApp final : IHostApplication {
   std::atomic<uint32_t> refs{1};

   tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override {
      if (!obj)
         return kInvalidArgument;
      if (same_iid(iid, FUnknown::iid) || same_iid(iid, IHostApplication::iid)) {
         addRef();
         *obj = static_cast<IHostApplication *>(this);
         return kResultOk;
      }
      *obj = nullptr;
      return kNoInterface;
   }
   uint32 PLUGIN_API addRef() override { return ++refs; }
   uint32 PLUGIN_API release() override {
      uint32_t n = --refs;
      if (n == 0)
         delete this;
      return n;
   }
   tresult PLUGIN_API getName(String128 name) override {
      if (!name)
         return kInvalidArgument;
      const char *s = "SRS VST3 Probe";
      int i = 0;
      for (; s[i] && i < 127; ++i)
         name[i] = static_cast<char16>(s[i]);
      name[i] = 0;
      return kResultOk;
   }
   tresult PLUGIN_API createInstance(TUID, TUID, void **obj) override {
      if (obj)
         *obj = nullptr;
      return kNoInterface;
   }
};

struct ProbeComponentHandler final : IComponentHandler {
   std::atomic<uint32_t> refs{1};
   int begin_edits = 0;
   int end_edits = 0;
   int perform_edits = 0;
   int restarts = 0;
   ParamID last_id = 0;
   double last_value = 0.0;

   tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override {
      if (!obj)
         return kInvalidArgument;
      if (same_iid(iid, FUnknown::iid) || same_iid(iid, IComponentHandler::iid)) {
         addRef();
         *obj = static_cast<IComponentHandler *>(this);
         return kResultOk;
      }
      *obj = nullptr;
      return kNoInterface;
   }
   uint32 PLUGIN_API addRef() override { return ++refs; }
   uint32 PLUGIN_API release() override {
      uint32_t n = --refs;
      if (n == 0)
         delete this;
      return n;
   }
   tresult PLUGIN_API beginEdit(ParamID id) override {
      ++begin_edits;
      last_id = id;
      return kResultOk;
   }
   tresult PLUGIN_API performEdit(ParamID id, ParamValue value) override {
      ++perform_edits;
      last_id = id;
      last_value = value;
      return kResultOk;
   }
   tresult PLUGIN_API endEdit(ParamID id) override {
      ++end_edits;
      last_id = id;
      return kResultOk;
   }
   tresult PLUGIN_API restartComponent(int32 flags) override {
      ++restarts;
      (void)flags;
      return kResultOk;
   }
};

struct ProbeFrame final : IPlugFrame {
   std::atomic<uint32_t> refs{1};
   int resizes = 0;
   tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override {
      if (!obj)
         return kInvalidArgument;
      if (same_iid(iid, FUnknown::iid) || same_iid(iid, IPlugFrame::iid)) {
         addRef();
         *obj = static_cast<IPlugFrame *>(this);
         return kResultOk;
      }
      *obj = nullptr;
      return kNoInterface;
   }
   uint32 PLUGIN_API addRef() override { return ++refs; }
   uint32 PLUGIN_API release() override {
      uint32_t n = --refs;
      if (n == 0)
         delete this;
      return n;
   }
   tresult PLUGIN_API resizeView(IPlugView *, ViewRect *) override {
      ++resizes;
      return kResultOk;
   }
};

struct MemStream : IBStream {
   std::string data;
   int64 pos = 0;
   std::atomic<uint32_t> refs{1};

   tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override {
      if (!obj)
         return kInvalidArgument;
      if (same_iid(iid, FUnknown::iid) || same_iid(iid, IBStream::iid)) {
         addRef();
         *obj = static_cast<IBStream *>(this);
         return kResultOk;
      }
      *obj = nullptr;
      return kNoInterface;
   }
   uint32 PLUGIN_API addRef() override { return ++refs; }
   uint32 PLUGIN_API release() override { return --refs; }
   tresult PLUGIN_API read(void *buffer, int32 numBytes, int32 *numBytesRead) override {
      if (!buffer || numBytes < 0)
         return kInvalidArgument;
      int64 avail = static_cast<int64>(data.size()) - pos;
      if (avail < 0)
         avail = 0;
      int32 take = static_cast<int32>(numBytes < avail ? numBytes : avail);
      if (take > 0)
         std::memcpy(buffer, data.data() + pos, static_cast<size_t>(take));
      pos += take;
      if (numBytesRead)
         *numBytesRead = take;
      return kResultOk;
   }
   tresult PLUGIN_API write(void *buffer, int32 numBytes, int32 *numBytesWritten) override {
      if (!buffer || numBytes < 0)
         return kInvalidArgument;
      if (pos < 0)
         return kInvalidArgument;
      size_t upos = static_cast<size_t>(pos);
      if (upos + static_cast<size_t>(numBytes) > data.size())
         data.resize(upos + static_cast<size_t>(numBytes));
      std::memcpy(&data[upos], buffer, static_cast<size_t>(numBytes));
      pos += numBytes;
      if (numBytesWritten)
         *numBytesWritten = numBytes;
      return kResultOk;
   }
   tresult PLUGIN_API seek(int64 p, int32 mode, int64 *result) override {
      int64 np = 0;
      if (mode == kIBSeekSet)
         np = p;
      else if (mode == kIBSeekCur)
         np = pos + p;
      else if (mode == kIBSeekEnd)
         np = static_cast<int64>(data.size()) + p;
      else
         return kInvalidArgument;
      if (np < 0)
         return kResultFalse;
      pos = np;
      if (result)
         *result = pos;
      return kResultOk;
   }
   tresult PLUGIN_API tell(int64 *p) override {
      if (!p)
         return kInvalidArgument;
      *p = pos;
      return kResultOk;
   }
};

struct ProbeParamQueue : IParamValueQueue {
   ParamID id = 0;
   std::vector<std::pair<int32, ParamValue>> points;
   std::atomic<uint32_t> refs{1};

   explicit ProbeParamQueue(ParamID i) : id(i) {}
   tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override {
      if (!obj)
         return kInvalidArgument;
      if (same_iid(iid, FUnknown::iid) || same_iid(iid, IParamValueQueue::iid)) {
         addRef();
         *obj = static_cast<IParamValueQueue *>(this);
         return kResultOk;
      }
      *obj = nullptr;
      return kNoInterface;
   }
   uint32 PLUGIN_API addRef() override { return ++refs; }
   uint32 PLUGIN_API release() override { return --refs; }
   ParamID PLUGIN_API getParameterId() override { return id; }
   int32 PLUGIN_API getPointCount() override { return static_cast<int32>(points.size()); }
   tresult PLUGIN_API getPoint(int32 index, int32 &sampleOffset, ParamValue &value) override {
      if (index < 0 || index >= static_cast<int32>(points.size()))
         return kInvalidArgument;
      sampleOffset = points[static_cast<size_t>(index)].first;
      value = points[static_cast<size_t>(index)].second;
      return kResultOk;
   }
   tresult PLUGIN_API addPoint(int32 sampleOffset, ParamValue value, int32 &index) override {
      points.push_back(std::make_pair(sampleOffset, value));
      index = static_cast<int32>(points.size() - 1);
      return kResultOk;
   }
};

struct ProbeParamChanges : IParameterChanges {
   std::vector<ProbeParamQueue *> queues;
   std::atomic<uint32_t> refs{1};

   ~ProbeParamChanges() {
      for (ProbeParamQueue *q : queues)
         q->release();
   }
   tresult PLUGIN_API queryInterface(const TUID iid, void **obj) override {
      if (!obj)
         return kInvalidArgument;
      if (same_iid(iid, FUnknown::iid) || same_iid(iid, IParameterChanges::iid)) {
         addRef();
         *obj = static_cast<IParameterChanges *>(this);
         return kResultOk;
      }
      *obj = nullptr;
      return kNoInterface;
   }
   uint32 PLUGIN_API addRef() override { return ++refs; }
   uint32 PLUGIN_API release() override { return --refs; }
   int32 PLUGIN_API getParameterCount() override { return static_cast<int32>(queues.size()); }
   IParamValueQueue *PLUGIN_API getParameterData(int32 index) override {
      if (index < 0 || index >= static_cast<int32>(queues.size()))
         return nullptr;
      return queues[static_cast<size_t>(index)];
   }
   IParamValueQueue *PLUGIN_API addParameterData(const ParamID &id, int32 &index) override {
      for (size_t i = 0; i < queues.size(); ++i) {
         if (queues[i]->id == id) {
            index = static_cast<int32>(i);
            return queues[i];
         }
      }
      ProbeParamQueue *q = new ProbeParamQueue(id);
      queues.push_back(q);
      index = static_cast<int32>(queues.size() - 1);
      return q;
   }
   void add(ParamID id, ParamValue value) {
      int32 idx = 0;
      IParamValueQueue *q = addParameterData(id, idx);
      int32 pidx = 0;
      if (q)
         q->addPoint(0, value, pidx);
   }
};

/* ------------------------------------------------------------------ */
/* Plugin instance wrapper                                            */
/* ------------------------------------------------------------------ */

struct Vst3Instance {
   HMODULE mod = nullptr;
   IPluginFactory *factory = nullptr;
   IComponent *component = nullptr;
   IEditController *controller = nullptr;
   IAudioProcessor *processor = nullptr;
   ProbeHostApp *host_app = nullptr;
   ProbeComponentHandler *handler = nullptr;
   bool initialized = false;
   bool single_component = true;
   bool active = false;
   bool processing = false;
   double sample_rate = 44100.0;
   uint32_t max_block = 1024;
   TUID class_id{};
   std::string class_name;
   std::string class_vendor;
   std::string class_version;
   std::string class_subcategories;
   int32 num_params = 0;
};

static void unload_instance(Vst3Instance *inst) {
   if (inst->processing && inst->processor) {
      inst->processor->setProcessing(false);
      inst->processing = false;
   }
   if (inst->active && inst->component) {
      inst->component->setActive(false);
      inst->active = false;
   }
   if (inst->controller && inst->initialized && !inst->single_component)
      inst->controller->terminate();
   if (inst->component && inst->initialized)
      inst->component->terminate();
   inst->initialized = false;
   if (inst->processor) {
      inst->processor->release();
      inst->processor = nullptr;
   }
   if (inst->controller) {
      if (!inst->single_component)
         inst->controller->release();
      inst->controller = nullptr;
   }
   if (inst->component) {
      inst->component->release();
      inst->component = nullptr;
   }
   if (inst->handler) {
      inst->handler->release();
      inst->handler = nullptr;
   }
   if (inst->host_app) {
      inst->host_app->release();
      inst->host_app = nullptr;
   }
   if (inst->factory) {
      inst->factory->release();
      inst->factory = nullptr;
   }
   if (inst->mod) {
      typedef bool(STDMETHODCALLTYPE * ExitDllFn)();
      ExitDllFn exit_dll =
          reinterpret_cast<ExitDllFn>(reinterpret_cast<void *>(GetProcAddress(inst->mod, "ExitDll")));
      if (exit_dll)
         exit_dll();
      FreeLibrary(inst->mod);
      inst->mod = nullptr;
   }
}

static bool load_instance(const char *path, Vst3Instance *inst, bool quiet) {
   *inst = Vst3Instance{};
   int wlen = MultiByteToWideChar(CP_UTF8, 0, path, -1, nullptr, 0);
   if (wlen <= 0) {
      std::fprintf(stderr, "invalid plugin path: %s\n", path);
      return false;
   }
   std::wstring wpath(static_cast<size_t>(wlen), L'\0');
   MultiByteToWideChar(CP_UTF8, 0, path, -1, &wpath[0], wlen);
   inst->mod = LoadLibraryW(wpath.c_str());
   if (!inst->mod) {
      std::fprintf(stderr, "LoadLibraryW(%s) failed: %lu\n", path,
                   static_cast<unsigned long>(GetLastError()));
      return false;
   }
   typedef bool(STDMETHODCALLTYPE * InitDllFn)();
   InitDllFn init_dll =
       reinterpret_cast<InitDllFn>(reinterpret_cast<void *>(GetProcAddress(inst->mod, "InitDll")));
   if (init_dll && !init_dll()) {
      std::fprintf(stderr, "InitDll failed\n");
      unload_instance(inst);
      return false;
   }
   typedef IPluginFactory *(STDMETHODCALLTYPE * GetFactoryFn)();
   GetFactoryFn get_factory = reinterpret_cast<GetFactoryFn>(
       reinterpret_cast<void *>(GetProcAddress(inst->mod, "GetPluginFactory")));
   if (!get_factory) {
      std::fprintf(stderr, "GetPluginFactory export missing\n");
      unload_instance(inst);
      return false;
   }
   inst->factory = get_factory();
   if (!inst->factory) {
      std::fprintf(stderr, "GetPluginFactory returned null\n");
      unload_instance(inst);
      return false;
   }
   int32 classes = inst->factory->countClasses();
   if (classes <= 0) {
      std::fprintf(stderr, "factory has no classes\n");
      unload_instance(inst);
      return false;
   }
   bool found = false;
   for (int32 i = 0; i < classes; ++i) {
      PClassInfo ci;
      std::memset(&ci, 0, sizeof(ci));
      if (inst->factory->getClassInfo(i, &ci) != kResultOk)
         continue;
      if (std::strcmp(ci.category, kVstAudioEffectClass) != 0)
         continue;
      std::memcpy(inst->class_id, ci.cid, sizeof(TUID));
      inst->class_name = ci.name;
      PFactoryInfo fi;
      std::memset(&fi, 0, sizeof(fi));
      if (inst->factory->getFactoryInfo(&fi) == kResultOk)
         inst->class_vendor = fi.vendor;
      IPluginFactory2 *f2 = nullptr;
      if (inst->factory->queryInterface(IPluginFactory2::iid, reinterpret_cast<void **>(&f2)) ==
              kResultOk &&
          f2) {
         PClassInfo2 ci2;
         std::memset(&ci2, 0, sizeof(ci2));
         if (f2->getClassInfo2(i, &ci2) == kResultOk) {
            inst->class_name = ci2.name;
            inst->class_vendor = ci2.vendor;
            inst->class_version = ci2.version;
            inst->class_subcategories = ci2.subCategories;
         }
         f2->release();
      }
      found = true;
      break;
   }
   if (!found) {
      std::fprintf(stderr, "no %s class exported\n", kVstAudioEffectClass);
      unload_instance(inst);
      return false;
   }
   if (inst->factory->createInstance(inst->class_id, IComponent::iid,
                                     reinterpret_cast<void **>(&inst->component)) != kResultOk ||
       !inst->component) {
      std::fprintf(stderr, "createInstance(IComponent) failed\n");
      unload_instance(inst);
      return false;
   }
   if (inst->component->queryInterface(IEditController::iid,
                                       reinterpret_cast<void **>(&inst->controller)) == kResultOk &&
       inst->controller) {
      inst->single_component = true;
   } else {
      TUID controller_cid = {};
      if (inst->component->getControllerClassId(controller_cid) == kResultOk &&
          inst->factory->createInstance(controller_cid, IEditController::iid,
                                        reinterpret_cast<void **>(&inst->controller)) ==
              kResultOk &&
          inst->controller) {
         inst->single_component = false;
      } else {
         std::fprintf(stderr, "no IEditController available\n");
         unload_instance(inst);
         return false;
      }
   }
   if (inst->controller->queryInterface(IAudioProcessor::iid,
                                        reinterpret_cast<void **>(&inst->processor)) != kResultOk ||
       !inst->processor) {
      if (inst->component->queryInterface(IAudioProcessor::iid,
                                          reinterpret_cast<void **>(&inst->processor)) != kResultOk ||
          !inst->processor) {
         std::fprintf(stderr, "no IAudioProcessor available\n");
         unload_instance(inst);
         return false;
      }
   }
   inst->host_app = new ProbeHostApp();
   inst->handler = new ProbeComponentHandler();
   if (inst->component->initialize(inst->host_app) != kResultOk) {
      std::fprintf(stderr, "component initialize failed\n");
      unload_instance(inst);
      return false;
   }
   if (!inst->single_component) {
      if (inst->controller->initialize(inst->host_app) != kResultOk) {
         std::fprintf(stderr, "controller initialize failed\n");
         unload_instance(inst);
         return false;
      }
   }
   inst->initialized = true;
   if (inst->controller->setComponentHandler(inst->handler) != kResultOk) {
      std::fprintf(stderr, "setComponentHandler failed\n");
      unload_instance(inst);
      return false;
   }
   inst->num_params = inst->controller->getParameterCount();
   if (!quiet)
      std::fprintf(stderr, "loaded VST3: class=\"%s\" vendor=\"%s\" version=\"%s\" params=%d\n",
                   inst->class_name.c_str(), inst->class_vendor.c_str(),
                   inst->class_version.c_str(), inst->num_params);
   return true;
}

static bool set_state_text(Vst3Instance *inst, const std::string &text) {
   MemStream stream;
   stream.data = text;
   stream.pos = 0;
   if (inst->component->setState(&stream) != kResultOk)
      return false;
   if (!inst->single_component) {
      MemStream cs;
      cs.data = text;
      cs.pos = 0;
      if (inst->controller->setComponentState(&cs) != kResultOk)
         return false;
   }
   return true;
}

static bool get_state_text(Vst3Instance *inst, std::string *out) {
   MemStream stream;
   if (inst->component->getState(&stream) != kResultOk)
      return false;
   *out = stream.data;
   return true;
}

static bool setup_audio(Vst3Instance *inst, double rate, uint32_t block) {
   int32 in_count = inst->component->getBusCount(kAudio, kInput);
   int32 out_count = inst->component->getBusCount(kAudio, kOutput);
   if (in_count != 1 || out_count != 1) {
      std::fprintf(stderr, "unexpected bus count: in=%d out=%d\n", in_count, out_count);
      return false;
   }
   SpeakerArrangement ins[1] = {SpeakerArr::kStereo};
   SpeakerArrangement outs[1] = {SpeakerArr::kStereo};
   inst->processor->setBusArrangements(ins, 1, outs, 1);
   inst->component->activateBus(kAudio, kInput, 0, true);
   inst->component->activateBus(kAudio, kOutput, 0, true);

   ProcessSetup setup{};
   setup.processMode = kRealtime;
   setup.symbolicSampleSize = kSample32;
   setup.maxSamplesPerBlock = static_cast<int32>(block > 1024 ? block : 1024);
   setup.sampleRate = rate;
   if (inst->processor->setupProcessing(setup) != kResultOk) {
      std::fprintf(stderr, "setupProcessing failed\n");
      return false;
   }
   inst->sample_rate = rate;
   inst->max_block = block;
   if (inst->component->setActive(true) != kResultOk) {
      std::fprintf(stderr, "setActive(true) failed\n");
      return false;
   }
   inst->active = true;
   if (inst->processor->setProcessing(true) != kResultOk) {
      std::fprintf(stderr, "setProcessing(true) failed\n");
      return false;
   }
   inst->processing = true;
   return true;
}

/* ------------------------------------------------------------------ */
/* Parameters / metadata                                              */
/* ------------------------------------------------------------------ */

static int param_index_by_id(Vst3Instance *inst, ParamID id) {
   for (int i = 0; i < inst->num_params; ++i) {
      ParameterInfo pi;
      std::memset(&pi, 0, sizeof(pi));
      if (inst->controller->getParameterInfo(i, pi) == kResultOk && pi.id == id)
         return i;
   }
   return -1;
}

static int engine_index_from_arg(const char *s) {
   if (!s)
      return -1;
   char *end = nullptr;
   long v = std::strtol(s, &end, 10);
   if (end && *end == '\0' && end != s)
      return (v >= 0 && v < ENGINE_COUNT && engine_available(static_cast<int>(v)))
                 ? static_cast<int>(v)
                 : -1;
   for (int e = 0; e < ENGINE_COUNT; ++e) {
      const EngineDef *ed = engine_def(e);
      if (ed && engine_available(e) &&
          (_stricmp(s, ed->id) == 0 || _stricmp(s, ed->short_name) == 0 ||
           _stricmp(s, ed->name) == 0))
         return e;
   }
   return -1;
}

static ParamID param_id_by_name(int engine, const std::string &name, const char *value,
                                bool *is_engine) {
   if (is_engine)
      *is_engine = false;
   if (name == "Engine" || name == "engine" || name == "Engine (choice)") {
      if (is_engine)
         *is_engine = true;
      return kEngineParamId;
   }
   for (int e = 0; e < ENGINE_COUNT; ++e) {
      if (engine >= 0 && e != engine)
         continue;
      const EngineDef *ed = engine_def(e);
      if (!ed)
         continue;
      for (int i = 0; i < ed->param_count; ++i) {
         const ParamDef *pd = param_def(e, i);
         if (pd && (name == pd->clap_name || name == pd->display_name))
            return param_id(e, i);
      }
   }
   (void)value;
   return 0;
}

static bool validate_listing(Vst3Instance *inst, bool print) {
   check(inst->class_name == "SRSWOW Wrapper", "class name = %s", inst->class_name.c_str());
   check(inst->class_subcategories.find("Fx") != std::string::npos,
         "VST3 subcategories include Fx: %s", inst->class_subcategories.c_str());
   check(inst->num_params == 84, "parameter count == 84 (got %d)", inst->num_params);

   int32 in_buses = inst->component->getBusCount(kAudio, kInput);
   int32 out_buses = inst->component->getBusCount(kAudio, kOutput);
   check(in_buses == 1 && out_buses == 1, "one audio input/output bus (%d/%d)", in_buses,
         out_buses);
   for (int dir = 0; dir < 2; ++dir) {
      BusInfo bi;
      std::memset(&bi, 0, sizeof(bi));
      if (inst->component->getBusInfo(kAudio, dir == 0 ? kInput : kOutput, 0, bi) == kResultOk) {
         check(bi.channelCount == 2 && bi.mediaType == kAudio, "bus %s: %d channels type='%s'",
               dir == 0 ? "in" : "out", bi.channelCount, utf16_to_utf8(bi.name).c_str());
      } else {
         check(false, "getBusInfo failed for %s", dir == 0 ? "in" : "out");
      }
      SpeakerArrangement arr = 0;
      check(inst->processor->getBusArrangement(dir == 0 ? kInput : kOutput, 0, arr) == kResultOk &&
                arr == SpeakerArr::kStereo,
            "bus %s arrangement is stereo", dir == 0 ? "in" : "out");
   }

   bool all_ok = true;
   int checked = 0;
   for (int i = 0; i < inst->num_params; ++i) {
      ParameterInfo pi;
      std::memset(&pi, 0, sizeof(pi));
      if (inst->controller->getParameterInfo(i, pi) != kResultOk) {
         check(false, "getParameterInfo(%d) failed", i);
         all_ok = false;
         continue;
      }
      const char *expected_name = nullptr;
      double minv = 0.0, maxv = 1.0, defv = 0.0;
      if (pi.id == kEngineParamId) {
         expected_name = "Engine (choice)";
         minv = 0.0;
         maxv = last_available_engine();
         defv = 0.0;
      } else {
         int e = -1, pidx = -1;
         uint32_t off = pi.id >= kParamIdBase ? pi.id - kParamIdBase : 0xffffffffu;
         if (pi.id >= kParamIdBase) {
            e = static_cast<int>(off / kParamIdStride);
            pidx = static_cast<int>(off % kParamIdStride);
         }
         const ParamDef *pd = (e >= 0 && e < ENGINE_COUNT) ? param_def(e, pidx) : nullptr;
         if (pd && param_id(e, pidx) == pi.id) {
            expected_name = pd->display_name;
            minv = pd->min_value;
            maxv = pd->max_value;
            defv = default_param_value(*pd);
         }
      }
      std::string title = utf16_to_utf8(pi.title);
      if (!expected_name || title != expected_name) {
         check(false, "param %d id=%u title='%s' expected='%s'", i, pi.id, title.c_str(),
               expected_name ? expected_name : "(unknown)");
         all_ok = false;
      }
      if ((pi.flags & ParameterInfo::kCanAutomate) == 0) {
         if (pi.id == kEngineParamId) {
            // Engine selector is intentionally not automatable (matches CLAP flags).
         } else {
            check(false, "param id=%u not automatable", pi.id);
            all_ok = false;
         }
      }
      if (pi.id == kEngineParamId) {
         if ((pi.flags & ParameterInfo::kIsList) == 0) {
            check(false, "Engine parameter not flagged as list");
            all_ok = false;
         }
      }
      double expect_default = (maxv > minv) ? (defv - minv) / (maxv - minv) : 0.0;
      if (std::fabs(pi.defaultNormalizedValue - expect_default) > 1e-4) {
         check(false, "param id=%u default normalized %g expected %g", pi.id,
               pi.defaultNormalizedValue, expect_default);
         all_ok = false;
      }
      char16 str[128] = {};
      std::string text;
      if (inst->controller->getParamStringByValue(pi.id, pi.defaultNormalizedValue, str) ==
          kResultOk) {
         text = utf16_to_utf8(str);
      }
      if (text.empty()) {
         check(false, "param id=%u has empty default text", pi.id);
         all_ok = false;
      } else {
         char16 in[128] = {};
         ascii_to_utf16(text, in, 128);
         ParamValue back = -1.0;
         if (inst->controller->getParamValueByString(pi.id, in, back) != kResultOk ||
             std::fabs(back - pi.defaultNormalizedValue) > 1e-4) {
            check(false, "param id=%u text roundtrip failed: '%s' -> %g expected %g", pi.id,
                  text.c_str(), back, pi.defaultNormalizedValue);
            all_ok = false;
         }
      }
      if (print) {
         std::printf(
             "VST3[%2d] id=%4u title=\"%s\" short=\"%s\" steps=%d def=%.6f flags=0x%x "
             "unit=%d text=\"%s\"\n",
             i, pi.id, title.c_str(), utf16_to_utf8(pi.shortTitle).c_str(), pi.stepCount,
             pi.defaultNormalizedValue, pi.flags, pi.unitId, text.c_str());
      }
      ++checked;
   }
   check(all_ok && checked == inst->num_params, "all VST3 params valid (%d checked)", checked);
   return all_ok;
}

/* ------------------------------------------------------------------ */
/* WAV I/O (same format as clap_probe)                                */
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
      std::fprintf(stderr, "%s: invalid WAV header\n", path);
      return false;
   }
   int bytes_per = bits / 8;
   if (bytes_per <= 0)
      return false;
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
   wr16(f, 3);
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
/* Audio processing                                                   */
/* ------------------------------------------------------------------ */

struct ProbeParamSet {
   ParamID id = 0;
   ParamValue normalized = 0.0;
};

static bool apply_param_changes(Vst3Instance *inst, const std::vector<ProbeParamSet> &sets,
                                std::vector<std::pair<ParamID, ParamValue>> *out_changes) {
   for (const ProbeParamSet &s : sets) {
      if (param_index_by_id(inst, s.id) < 0) {
         check(false, "param id %u not present in VST3 plugin", s.id);
         return false;
      }
      inst->controller->setParamNormalized(s.id, s.normalized);
      out_changes->push_back(std::make_pair(s.id, s.normalized));
   }
   return true;
}

static bool process_audio(Vst3Instance *inst, const std::vector<float> &input, int frames,
                          uint32_t block, bool in_place,
                          const std::vector<std::pair<ParamID, ParamValue>> &first_changes,
                          std::vector<float> *out_audio) {
   out_audio->assign(static_cast<size_t>(frames) * 2, 0.0f);
   std::vector<float> in_l(block), in_r(block), out_l(block), out_r(block);
   bool first = true;
   for (int off = 0; off < frames; off += static_cast<int>(block)) {
      uint32_t n = static_cast<uint32_t>(frames - off);
      if (n > block)
         n = block;
      for (uint32_t i = 0; i < n; ++i) {
         in_l[i] = input[2 * (off + static_cast<int>(i))];
         in_r[i] = input[2 * (off + static_cast<int>(i)) + 1];
      }
      float *in_ptrs[2] = {in_l.data(), in_r.data()};
      float *out_ptrs[2] = {in_place ? in_l.data() : out_l.data(),
                            in_place ? in_r.data() : out_r.data()};
      AudioBusBuffers in_bus{}, out_bus{};
      in_bus.numChannels = 2;
      in_bus.channelBuffers32 = in_ptrs;
      out_bus.numChannels = 2;
      out_bus.channelBuffers32 = out_ptrs;

      ProbeParamChanges changes;
      if (first) {
         for (const auto &c : first_changes)
            changes.add(c.first, c.second);
         first = false;
      }
      ProcessData data{};
      data.processMode = kRealtime;
      data.symbolicSampleSize = kSample32;
      data.numSamples = static_cast<int32>(n);
      data.numInputs = 1;
      data.numOutputs = 1;
      data.inputs = &in_bus;
      data.outputs = &out_bus;
      data.inputParameterChanges = changes.getParameterCount() > 0 ? &changes : nullptr;
      if (inst->processor->process(data) != kResultOk) {
         check(false, "IAudioProcessor::process failed at frame %d", off);
         return false;
      }
      const float *rl = out_ptrs[0];
      const float *rr = out_ptrs[1];
      for (uint32_t i = 0; i < n; ++i) {
         (*out_audio)[2 * (off + static_cast<int>(i))] = rl[i];
         (*out_audio)[2 * (off + static_cast<int>(i)) + 1] = rr[i];
      }
   }
   return true;
}

struct ProcessOptions {
   const char *in_path = nullptr;
   const char *out_path = nullptr;
   const char *state_in = nullptr;
   const char *state_out = nullptr;
   int engine = -1;
   int rate = 0;
   uint32_t block = 1024;
   bool in_place = false;
   std::vector<std::pair<std::string, std::string>> set_args;
};

static bool run_process(Vst3Instance *inst, const ProcessOptions &opt) {
   if (g_verbose)
      validate_listing(inst, false);

   std::string state_text;
   bool have_state = false;
   if (opt.state_in) {
      FILE *f = std::fopen(opt.state_in, "rb");
      if (!f) {
         check(false, "cannot open state file %s", opt.state_in);
         return false;
      }
      std::fseek(f, 0, SEEK_END);
      long len = std::ftell(f);
      std::fseek(f, 0, SEEK_SET);
      state_text.resize(static_cast<size_t>(len > 0 ? len : 0));
      if (len > 0)
         std::fread(&state_text[0], 1, state_text.size(), f);
      std::fclose(f);
      have_state = true;
   } else if (opt.engine >= 0) {
      char buf[128];
      std::snprintf(buf, sizeof(buf), "srswow-wrapper-state=1\nengine=%d\n", opt.engine);
      state_text = buf;
      have_state = true;
   }
   if (have_state && !set_state_text(inst, state_text)) {
      check(false, "VST3 setState failed");
      return false;
   }

   WavData wav;
   if (!read_wav(opt.in_path, &wav))
      return false;
   std::vector<float> input;
   to_stereo(wav, &input);
   int frames = static_cast<int>(input.size() / 2);
   int rate = opt.rate > 0 ? opt.rate : wav.sample_rate;
   uint32_t block = opt.block > 0 ? opt.block : 1024;

   std::vector<ProbeParamSet> sets;
   std::vector<std::pair<ParamID, ParamValue>> changes;
   for (const auto &kv : opt.set_args) {
      bool is_engine = false;
      ParamID id = param_id_by_name(opt.engine, kv.first, kv.second.c_str(), &is_engine);
      if (id == 0) {
         check(false, "unknown parameter '%s'", kv.first.c_str());
         return false;
      }
      if (is_engine || id == kEngineParamId) {
         // Engine selection is applied through the project state path above;
         // a host automation change while active is deferred to the main thread.
         int e = engine_index_from_arg(kv.second.c_str());
         if (e >= 0 && !have_state) {
            char buf[128];
            std::snprintf(buf, sizeof(buf), "srswow-wrapper-state=1\nengine=%d\n", e);
            if (!set_state_text(inst, buf)) {
               check(false, "VST3 setState(engine) failed");
               return false;
            }
            have_state = true;
         }
         continue;
      }
      char16 text[128] = {};
      ascii_to_utf16(kv.second, text, 128);
      ParamValue norm = -1.0;
      if (inst->controller->getParamValueByString(id, text, norm) != kResultOk) {
         check(false, "VST3 getParamValueByString failed for %s=%s", kv.first.c_str(),
               kv.second.c_str());
         return false;
      }
      ProbeParamSet ps;
      ps.id = id;
      ps.normalized = norm;
      sets.push_back(ps);
   }
   if (!apply_param_changes(inst, sets, &changes))
      return false;

   if (!setup_audio(inst, static_cast<double>(rate), block))
      return false;

   std::vector<float> output;
   if (!process_audio(inst, input, frames, block, opt.in_place, changes, &output))
      return false;

   if (inst->processing) {
      inst->processor->setProcessing(false);
      inst->processing = false;
   }
   if (inst->active) {
      inst->component->setActive(false);
      inst->active = false;
   }

   if (opt.out_path && !write_wav_float(opt.out_path, rate, 2, output)) {
      check(false, "cannot write %s", opt.out_path);
      return false;
   }
   double peak = 0.0, energy = 0.0;
   for (float s : output) {
      peak = std::fmax(peak, std::fabs(s));
      energy += static_cast<double>(s) * s;
   }
   std::fprintf(stderr, "processed %d frames at %d Hz, peak=%.6f rms=%.6f\n", frames, rate, peak,
                output.empty() ? 0.0 : std::sqrt(energy / output.size()));
   if (opt.state_out) {
      std::string st;
      if (!get_state_text(inst, &st)) {
         check(false, "VST3 getState failed");
         return false;
      }
      FILE *f = std::fopen(opt.state_out, "wb");
      if (!f) {
         check(false, "cannot write state file %s", opt.state_out);
         return false;
      }
      if (!st.empty())
         std::fwrite(st.data(), 1, st.size(), f);
      std::fclose(f);
   }
   return true;
}

/* ------------------------------------------------------------------ */
/* Self test / GUI test                                               */
/* ------------------------------------------------------------------ */

static bool cmd_selftest(Vst3Instance *inst, const char *wav_path) {
   bool ok = validate_listing(inst, false);
   if (!ok)
      return false;
   std::string st;
   check(get_state_text(inst, &st) && st.rfind("srswow-wrapper-state=1", 0) == 0,
         "getState wrote CLAP state header");
   check(st.find("config.4.path_hex=") != std::string::npos,
         "VST3 state contains CLAP per-engine config");

   ParamID gain_id = 0;
   for (int e = 0; e < ENGINE_COUNT && !gain_id; ++e) {
      const EngineDef *ed = engine_def(e);
      for (int i = 0; i < ed->param_count; ++i) {
         const ParamDef *pd = param_def(e, i);
         if (pd && std::strcmp(pd->clap_name, "InputGain") == 0 && pd->kind == PARAM_FLOAT) {
            gain_id = param_id(e, i);
            break;
         }
      }
   }
   check(gain_id != 0, "found float InputGain parameter");
   if (gain_id) {
      const ParamDef *pd = nullptr;
      int ge = -1, gi = -1;
      if (param_id(0, 0) != 0) {
         // resolve InputGain slot for engine 0 specifically
         const EngineDef *ed = engine_def(0);
         for (int i = 0; i < ed->param_count; ++i) {
            const ParamDef *p = param_def(0, i);
            if (p && std::strcmp(p->clap_name, "InputGain") == 0) {
               ge = 0;
               gi = i;
               pd = p;
               break;
            }
         }
      }
      if (pd) {
         double target = 0.42;
         char buf[128];
         std::snprintf(buf, sizeof(buf), "srswow-wrapper-state=1\nengine=0\nparam.%u=%.6f\n",
                       static_cast<unsigned>(param_id(ge, gi)), target);
         check(set_state_text(inst, buf), "setState restored synthetic state");
         ParameterInfo pi;
         std::memset(&pi, 0, sizeof(pi));
         int idx = param_index_by_id(inst, param_id(ge, gi));
         inst->controller->getParameterInfo(idx, pi);
         double norm = inst->controller->getParamNormalized(param_id(ge, gi));
         double plain = norm * (pd->max_value - pd->min_value) + pd->min_value;
         check(std::fabs(plain - target) < 1e-4, "controller param synced after setState (%g)",
               plain);
         std::string st2;
         check(get_state_text(inst, &st2) &&
                   st2.find("param." + std::to_string(param_id(ge, gi))) != std::string::npos,
               "state roundtrip contains updated parameter");
         double before = inst->controller->getParamNormalized(param_id(ge, gi));
         check(!set_state_text(inst, "not-a-state\n"), "invalid state rejected");
         check(std::fabs(inst->controller->getParamNormalized(param_id(ge, gi)) - before) < 1e-9,
               "invalid state preserved parameter value");
      }
   }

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
   std::vector<float> out0, out1;
   std::string state0 = "srswow-wrapper-state=1\nengine=0\n";
   check(set_state_text(inst, state0), "setState for engine 0");
   check(setup_audio(inst, rate, 1024), "setup audio engine 0");
   std::vector<std::pair<ParamID, ParamValue>> no_changes;
   check(process_audio(inst, input, frames, 1024, false, no_changes, &out0),
         "processed engine 0");
   double peak0 = 0.0, energy0 = 0.0;
   for (float s : out0) {
      peak0 = std::fmax(peak0, std::fabs(s));
      energy0 += static_cast<double>(s) * s;
   }
   check(peak0 > 1e-5 && energy0 > 1e-8, "engine 0 produced audio (peak %.6f)", peak0);
   inst->processor->setProcessing(false);
   inst->processing = false;
   inst->component->setActive(false);
   inst->active = false;

   std::string state1 = "srswow-wrapper-state=1\nengine=1\n";
   check(set_state_text(inst, state1), "setState for engine 1");
   check(setup_audio(inst, rate, 1024), "setup audio engine 1");
   check(process_audio(inst, input, frames, 1024, false, no_changes, &out1),
         "processed engine 1");
   double peak1 = 0.0, diff = 0.0;
   for (size_t i = 0; i < out1.size(); ++i) {
      peak1 = std::fmax(peak1, std::fabs(out1[i]));
      diff += std::fabs(out0[i] - out1[i]);
   }
   check(peak1 > 1e-5 && diff > 1e-4, "engine 1 produced distinct audio (peak %.6f diff %.6f)",
         peak1, diff / (out1.empty() ? 1.0 : out1.size()));
   inst->processor->setProcessing(false);
   inst->processing = false;
   inst->component->setActive(false);
   inst->active = false;
   return g_failures == 0;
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
   int len = GetWindowTextLengthW(hwnd);
   std::wstring text(static_cast<size_t>(len) + 1, L'\0');
   int copied = GetWindowTextW(hwnd, &text[0], len + 1);
   text.resize(static_cast<size_t>(copied > 0 ? copied : 0));
   return text;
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

static void pump_messages(int ms) {
   DWORD start = GetTickCount();
   MSG msg;
   do {
      while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
         TranslateMessage(&msg);
         DispatchMessageW(&msg);
      }
      Sleep(10);
   } while (static_cast<int>(GetTickCount() - start) < ms);
}

static bool cmd_gui_test(Vst3Instance *inst) {
   check(setup_audio(inst, 44100.0, 1024), "setup audio for GUI test");
   IPlugView *view = inst->controller->createView(ViewType::kEditor);
   check(view != nullptr, "IEditController::createView returned a view");
   if (!view)
      return false;
   check(view->isPlatformTypeSupported(kPlatformTypeHWND) == kResultOk,
         "view supports HWND platform");
   ProbeFrame *frame = new ProbeFrame();
   check(view->setFrame(frame) == kResultOk, "view setFrame");
   ViewRect size{};
   check(view->getSize(&size) == kResultOk && size.getWidth() >= 720 &&
             size.getHeight() >= 800 && size.getHeight() > 0 &&
             std::fabs(static_cast<double>(size.getWidth()) /
                           static_cast<double>(size.getHeight()) -
                       720.0 / 800.0) < 0.02,
         "view size %dx%d", size.getWidth(), size.getHeight());

   WNDCLASSW wc;
   std::memset(&wc, 0, sizeof(wc));
   wc.lpfnWndProc = DefWindowProcW;
   wc.hInstance = GetModuleHandleW(nullptr);
   wc.lpszClassName = L"SrsVst3ProbeHostWindow";
   RegisterClassW(&wc);
   HWND parent = CreateWindowExW(0, wc.lpszClassName, L"VST3 probe host", WS_OVERLAPPEDWINDOW,
                                 0, 0, 760, 560, nullptr, nullptr, wc.hInstance, nullptr);
   check(parent != nullptr, "created host parent window");
   if (parent) {
      check(view->attached(parent, kPlatformTypeHWND) == kResultOk, "view attached to HWND");
      HWND editor = GetWindow(parent, GW_CHILD);
      HWND panel = find_child_class(editor, L"SRSWOWWrapperParamPanel");
      check(editor && panel, "embedded parameter panel present");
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
      HBITMAP engine_bmp =
          engine_logo ? reinterpret_cast<HBITMAP>(SendMessageW(engine_logo, STM_GETIMAGE, IMAGE_BITMAP, 0))
                      : nullptr;
      check(about_bmp && engine_bmp, "SRS and engine logos are displayed");
      HWND status_edit = find_control_id(editor, 1006);
      std::wstring gui_status = status_edit ? control_text(status_edit) : L"";
      check(gui_status.find(L"DLL version ") != std::wstring::npos,
            "GUI status shows engine DLL version");
      HWND enable = find_control_id(editor, 2000);
      HWND speaker = find_control_id(editor, 2004);
      HWND focus = find_control_id(editor, 2007);
      check(enable && control_class(enable) == L"Button" &&
                (GetWindowLongW(enable, GWL_STYLE) & BS_TYPEMASK) == BS_AUTOCHECKBOX,
            "on/off parameter is a checkbox");
      check(speaker && control_class(speaker) == L"ComboBox" &&
                SendMessageW(speaker, CB_GETCOUNT, 0, 0) == 8,
            "choice parameter is a combobox with all choices");
      check(focus && control_class(focus) == L"msctls_trackbar32",
            "numeric parameter is a trackbar");
      HWND cmb_engine = find_control_id(editor, 1001);
      check(cmb_engine && SendMessageW(cmb_engine, CB_GETCOUNT, 0, 0) == 4,
            "engine combobox excludes disabled WOW XT");
      HWND tooltip = find_plugin_tooltip(panel);
      int tool_count =
          tooltip ? static_cast<int>(SendMessageW(tooltip, TTM_GETTOOLCOUNT, 0, 0)) : 0;
      check(tooltip && tool_count == 38, "parameter descriptions attached as tooltips (%d tools)",
            tool_count);

      // Toggle the Enable checkbox and let the wrapper's idle timer publish
      // the change; the component state should show the updated CLAP value.
      SendMessageW(enable, BM_CLICK, 0, 0);
      pump_messages(300);
      std::string st;
      check(get_state_text(inst, &st) && st.find("param.1000=0") != std::string::npos,
            "GUI checkbox updated CLAP state (param.1000=0)");
      check(inst->handler->perform_edits + inst->handler->begin_edits > 0,
            "GUI edit reached IComponentHandler (%d begin, %d perform, %d end)",
            inst->handler->begin_edits, inst->handler->perform_edits, inst->handler->end_edits);

      check(view->removed() == kResultOk, "view removed");
      pump_messages(30);
      DestroyWindow(parent);
   }
   frame->release();
   view->release();
   return g_failures == 0;
}

/* ------------------------------------------------------------------ */
/* main                                                               */
/* ------------------------------------------------------------------ */

int main(int argc, char **argv) {
   const char *plugin_path = nullptr;
   const char *command = nullptr;
   ProcessOptions opt;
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
      else if (std::strcmp(a, "--process") == 0)
         command = "process";
      else if (std::strcmp(a, "--list") == 0)
         command = "list";
      else if (std::strcmp(a, "--selftest") == 0)
         command = "selftest";
      else if (std::strcmp(a, "--gui-test") == 0)
         command = "gui-test";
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
         opt.block = static_cast<uint32_t>(std::max(1, std::atoi(need(a))));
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
   if (!plugin_path || !command) {
      std::fprintf(stderr, "usage: vst3_probe --plugin <path> "
                           "<--list|--process|--selftest|--gui-test> ...\n");
      return 2;
   }

   engine_tables_init();
   Vst3Instance inst;
   if (!load_instance(plugin_path, &inst, !g_verbose))
      return 1;

   int exit_code = 1;
   if (std::strcmp(command, "list") == 0) {
      exit_code = (validate_listing(&inst, true) && g_failures == 0) ? 0 : 1;
   } else if (std::strcmp(command, "process") == 0) {
      exit_code = run_process(&inst, opt) ? 0 : 1;
   } else if (std::strcmp(command, "selftest") == 0) {
      exit_code = cmd_selftest(&inst, opt.in_path) ? 0 : 1;
   } else if (std::strcmp(command, "gui-test") == 0) {
      exit_code = cmd_gui_test(&inst) ? 0 : 1;
   }

   unload_instance(&inst);
   return exit_code;
}
