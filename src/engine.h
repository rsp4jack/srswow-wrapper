#ifndef SRS_ENGINE_H
#define SRS_ENGINE_H

#include <windows.h>
#include <objbase.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "engine_tables.h"

namespace srs {

/* ------------------------------------------------------------------ */
/* COM interfaces (vtable order copied from the verified CLI interop)  */
/* ------------------------------------------------------------------ */

struct ISRSWOWXT : public IUnknown {
   virtual HRESULT STDMETHODCALLTYPE get_Enable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_Enable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_InputGain(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_InputGain(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_OutputGain(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_OutputGain(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_SampleRate(uint32_t *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_SampleRate(uint32_t v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_SRSEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_SRSEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_SRSHeadphone(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_SRSHeadphone(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_SRS3DMode(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_SRS3DMode(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_SRS3DLevel(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_SRS3DLevel(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassSpeakerSize(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassSpeakerSize(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassLevel(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassLevel(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassTestModeEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassTestModeEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_FocusEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_FocusEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_FocusLevel(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_FocusLevel(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_LimiterEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_LimiterEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_LimiterLevel(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_LimiterLevel(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE Process(uint32_t numSamples, float *pdata) = 0;
   virtual HRESULT STDMETHODCALLTYPE InitializeWOW() = 0;
   virtual HRESULT STDMETHODCALLTYPE ProcessEx(uint32_t numSamples, float *pdata) = 0;
   virtual HRESULT STDMETHODCALLTYPE Load() = 0;
   virtual HRESULT STDMETHODCALLTYPE Store() = 0;
};

struct ISRS_HP360 : public IUnknown {
   virtual HRESULT STDMETHODCALLTYPE get_Enable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_Enable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_InputGain(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_InputGain(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_OutputGain(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_OutputGain(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_BypassGain(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_BypassGain(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_InputMode(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_InputMode(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassControl(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassControl(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassSpeakerSize(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassSpeakerSize(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_HeadphoneEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_HeadphoneEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_DefinitionEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_DefinitionEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_DefinitionControl(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_DefinitionControl(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_DialogClarityEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_DialogClarityEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_DialogClarityControl(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_DialogClarityControl(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE Process(void *const *in_out_buffer, int sample_count) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_SampleRate(uint32_t v) = 0;
};

/* Base 28 properties + InitFormat + Process, followed by OutputMode (HD IID). */
struct ISRS_TruSurroundHD : public IUnknown {
   virtual HRESULT STDMETHODCALLTYPE get_Enable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_Enable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_InputGain(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_InputGain(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_OutputGain(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_OutputGain(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_BypassGain(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_BypassGain(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_InputMode(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_InputMode(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_SurroundLevelControl(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_SurroundLevelControl(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassFrontEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassFrontEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassFrontControl(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassFrontControl(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassFrontSpeakerSize(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassFrontSpeakerSize(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TrubassSubwooferEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TrubassSubwooferEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassSubwooferControl(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassSubwooferControl(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassSubwooferSpeakerSize(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassSubwooferSpeakerSize(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassSubwooferCrossover(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassSubwooferCrossover(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_DefinitionFrontEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_DefinitionFrontEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_DefinitionFrontControl(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_DefinitionFrontControl(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_DefinitionCenterEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_DefinitionCenterEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_DefinitionCenterControl(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_DefinitionCenterControl(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_DialogClarityEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_DialogClarityEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_DialogClarityControl(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_DialogClarityControl(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_WOWHDSRS3DEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_WOWHDSRS3DEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_WOWHDSRS3DMode(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_WOWHDSRS3DMode(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_WOWHDSRS3DSpaceControl(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_WOWHDSRS3DSpaceControl(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_WOWHDSRS3DCenterControl(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_WOWHDSRS3DCenterControl(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_WOWHDSRS3DHighBitRate(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_WOWHDSRS3DHighBitRate(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_WOWHDFOCUSEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_WOWHDFOCUSEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_WOWHDFOCUSControl(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_WOWHDFOCUSControl(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_WOWHDLimiterEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_WOWHDLimiterEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_WOWHDLimiterControl(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_WOWHDLimiterControl(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE InitFormat(float sample_rate, int16_t in_channels,
                                                 uint32_t input_mask, int16_t out_channels,
                                                 uint32_t out_mask) = 0;
   virtual HRESULT STDMETHODCALLTYPE Process(void *in_buffer, void *out_buffer, int num_samples) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_OutputMode(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_OutputMode(int v) = 0;
};

struct ISRSTruSurroundXTBlock : public IUnknown {
   virtual HRESULT STDMETHODCALLTYPE TruSurroundXT(void *const *input, void *const *output,
                                                   uint32_t num_samples) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruSurroundMode(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruSurroundMode(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TSEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TSEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_DialogClarityEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_DialogClarityEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_DialogClarityLevel(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_DialogClarityLevel(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TBEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TBEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TBLevel(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TBLevel(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TBSpeakerSize(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TBSpeakerSize(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_SampleRate(uint32_t *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_SampleRate(uint32_t v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_MatrixDecode(int8_t *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_MatrixDecode(int8_t v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_Headphone(int8_t *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_Headphone(int8_t v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_OutputGain(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_OutputGain(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_InputGain(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_InputGain(float v) = 0;
};

struct ISRS_WOWHD : public IUnknown {
   virtual HRESULT STDMETHODCALLTYPE get_SampleRate(uint32_t *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_SampleRate(uint32_t v) = 0;
   virtual HRESULT STDMETHODCALLTYPE Process(float *stereo_buffer, uint32_t num_samples) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_Enable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_Enable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_SRSEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_SRSEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_LimiterEnable(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_LimiterEnable(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_HighBitRate(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_HighBitRate(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassSpeakerSize(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassSpeakerSize(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_SRSSpeakerSize(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_SRSSpeakerSize(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_SRSMode(int *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_SRSMode(int v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_FocusLevel(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_FocusLevel(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_CenterLevel(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_CenterLevel(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_SpaceLevel(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_SpaceLevel(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_TruBassLevel(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_TruBassLevel(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_DefinitionLevel(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_DefinitionLevel(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_LimiterLevel(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_LimiterLevel(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_InputGain(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_InputGain(float v) = 0;
   virtual HRESULT STDMETHODCALLTYPE get_OutputGain(float *v) = 0;
   virtual HRESULT STDMETHODCALLTYPE put_OutputGain(float v) = 0;
};

/* ------------------------------------------------------------------ */
/* Engine backend                                                      */
/* ------------------------------------------------------------------ */

std::string wide_to_utf8(const std::wstring &s);
std::wstring utf8_to_wide(const std::string &s);
std::wstring module_directory(HMODULE module);
std::wstring path_join(const std::wstring &a, const std::wstring &b);
std::wstring engine_bundled_dll_dir(const std::wstring &plugin_dir);

class Engine {
public:
   Engine();
   ~Engine();

   Engine(const Engine &) = delete;
   Engine &operator=(const Engine &) = delete;

   /*
    * Loads and configures the engine.
    * clap_values: array of engine param_count CLAP plain values.
    * plugin_dir: directory containing the .clap (for bundled engines).
    * Returns true on success; err holds a human-readable reason on failure.
    */
   bool load(int engine_id, int load_mode, const std::wstring &explicit_path,
             uint32_t sample_rate, const double *clap_values,
             const std::wstring &plugin_dir, std::string &err);
   void unload();

   bool is_loaded() const { return loaded_; }
   int engine_id() const { return engine_id_; }
   int load_source() const { return load_source_; } /* 0 none, 1 direct, 2 COM */
   const std::wstring &loaded_path() const { return loaded_path_; }
   /* File version of the loaded engine DLL ("a.b.c.d"), or empty if unavailable. */
   std::string loaded_version() const;

   /* Sets an engine property by actual property index using a CLAP plain value. */
   bool set_param(int prop, double clap_value, std::string &err);
   /* Sets an engine property by actual property index using the actual value (int or float). */
   bool set_param_actual(int prop, float actual_value, std::string &err);

   /* Processes interleaved stereo; in and out may be the same pointer. */
   bool process(const float *in, float *out, uint32_t frames, std::string &err);

private:
   bool load_in_process(int engine_id, int load_mode, const std::wstring &explicit_path,
                        uint32_t sample_rate, const double *clap_values,
                        const std::wstring &plugin_dir, std::string &err);
   bool try_direct(const std::wstring &dll_path, std::string &err);
   bool try_com(std::string &err);
   bool apply_all_defaults_or_values(const double *clap_values, std::string &err);
   bool put_prop(int prop, float actual, std::string &err);
   bool set_sample_rate_prop(uint32_t rate, std::string &err);
   bool init_format(uint32_t rate, std::string &err);

   int engine_id_;
   int load_source_;
   bool loaded_;
   bool com_initialized_;
   HMODULE mod_;
   void *obj_;
   ISRS_WOWHD *wow_;
   ISRS_HP360 *hp_;
   ISRS_TruSurroundHD *tshd_;
   ISRSTruSurroundXTBlock *tsxt_;
   ISRSWOWXT *wowxt_;
   uint32_t rate_;
   std::wstring loaded_path_;

   /* Preallocated scratch for process(); no allocation on the audio path. */
   std::vector<float> in_tmp_;
   std::vector<float> out_tmp_;
   std::vector<float> hp_buf_;      /* 8 * 128 */
   void *hp_ptrs_[8];
   std::vector<float> tsxt_in_;     /* 7 * 1024 */
   std::vector<float> tsxt_out_;    /* 2 * 1024 */
   void *tsxt_in_ptrs_[7];
   void *tsxt_out_ptrs_[2];
};

} // namespace srs

#endif
