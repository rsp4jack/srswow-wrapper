#include "engine_tables.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace srs {
namespace {

/* ------------------------------------------------------------------ */
/* Shared choice tables                                               */
/* ------------------------------------------------------------------ */

const int32_t kValues0_1[2] = {0, 1};
const int32_t kValues0_3[4] = {0, 1, 2, 3};
const int32_t kValues0_4[5] = {0, 1, 2, 3, 4};
const int32_t kValues0_7[8] = {0, 1, 2, 3, 4, 5, 6, 7};
const int32_t kValues0_11[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};

const char *const kSpeakerTexts[8] = {
    "40 Hz (smallest)", "60 Hz", "100 Hz", "150 Hz",
    "200 Hz", "250 Hz", "300 Hz", "400 Hz (largest)"};

const char *const kSubwooferSizeTexts[5] = {
    "Size 0 (smallest)", "Size 1", "Size 2", "Size 3", "Size 4 (largest)"};

const char *const kCrossoverTexts[4] = {
    "80 Hz", "120 Hz", "160 Hz", "200 Hz"};

/* ------------------------------------------------------------------ */
/* Engine 0: SRS WOW HD (SRSWOW / SRSWOW64)                           */
/* ------------------------------------------------------------------ */

const char *const kWowHdSrsModeTexts[4] = {
    "Mono input / stereo output",
    "Single speaker",
    "Stereo (default)",
    "Extreme"};

const char *const kWowHdSpeakerSizeTexts[2] = {
    "Speaker",
    "Headphone"};

const ParamDef kWowHdParams[] = {
    {"Enable", "Enable (on/off)", "on/off",
     "Master switch. On enables the full SRS WOW HD chain; Off passes the stereo input through unchanged at unity gain.",
     PARAM_BOOL, 1, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"SRSEnable", "SRS 3D Enable (on/off)", "on/off",
     "Turns the SRS 3D spatial stage on or off. When off, the side/anti-phase component is no longer widened or emphasized, so the stereo image becomes narrower while centered bass and midrange remain mostly unchanged.",
     PARAM_BOOL, 2, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"LimiterEnable", "Limiter Enable (on/off)", "on/off",
     "Turns the slow-release output limiter on or off. The limiter smoothly reduces gain on loud peaks to prevent excessive output; it is not a hard clipper, so output can still exceed 1.0. Set LimiterLevel to 0 to make it effectively inactive.",
     PARAM_BOOL, 3, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"HighBitRate", "High Bit Rate (on/off)", "on/off",
     "High-bitrate / high-frequency detail mode. Intended to preserve more high-frequency detail on bright material; its audible effect is subtle, mainly a small change in side/anti-phase high-frequency response.",
     PARAM_BOOL, 4, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"TruBassSpeakerSize", "TruBass Speaker Size (choice)", "choice",
     "TruBass speaker-size match, 40 Hz to 400 Hz. Smaller sizes concentrate the boost in deep bass; larger sizes shift the low-frequency emphasis upward into the low-mids to match smaller speakers.",
     PARAM_CHOICE, 5, 0, 7, 1, 0, 8, kValues0_7, kSpeakerTexts},
    {"SRSSpeakerSize", "SRS Speaker Size (choice)", "choice",
     "Chooses speaker or headphone tuning for the SRS 3D stage, adjusting the spatial matrix for the intended playback transducers.",
     PARAM_CHOICE, 6, 0, 1, 0, 0, 2, kValues0_1, kWowHdSpeakerSizeTexts},
    {"SRSMode", "SRS Mode (choice)", "choice",
     "Selects the SRS 3D stereo matrix topology. Mono input folds L/R together for a strong centered image with no side (anti-phase) output; Single speaker uses a narrow single-speaker layout; Stereo is the normal cross-fed stereo enhancement; Extreme gives the widest side/anti-phase enhancement.",
     PARAM_CHOICE, 7, 0, 3, 2, 0, 4, kValues0_3, kWowHdSrsModeTexts},
    {"FocusLevel", "Focus Level (0..1)", "0..1",
     "Adjusts Focus presence boost, 0..1. It lifts midrange and treble (roughly 300 Hz and up) to make vocals and instruments more forward; bass is largely unaffected. Default 0.43.",
     PARAM_FLOAT, 8, 0, 1, 0.43, 2, 0, nullptr, nullptr},
    {"CenterLevel", "Center Level (0..1)", "0..1",
     "Controls how much of the in-phase center (vocal/lead) signal is kept. Lowering it strongly attenuates centered content (near 0 it almost removes it) while leaving side/anti-phase content intact; raising it boosts the center and presence range. Default 0.64.",
     PARAM_FLOAT, 9, 0, 1, 0.64, 2, 0, nullptr, nullptr},
    {"SpaceLevel", "Space Level (0..1)", "0..1",
     "Controls spatial width by adjusting the side/difference (L-R) signal. 0 removes nearly all side content and collapses the stereo image while leaving centered (L=R) material unchanged; 1.0 gives full wide 3D enhancement. Default 1.0.",
     PARAM_FLOAT, 10, 0, 1, 1.0, 2, 0, nullptr, nullptr},
    {"TruBassLevel", "TruBass Level (0..1)", "0..1",
     "Adjusts TruBass bass enhancement, 0..1. TruBass adds low-bass gain and generates bass harmonics so deep bass is audible on small speakers; 0 turns the effect off and 1 gives maximum. Default 0.74.",
     PARAM_FLOAT, 11, 0, 1, 0.74, 2, 0, nullptr, nullptr},
    {"DefinitionLevel", "Definition Level (0..4)", "0..4",
     "Adjusts Definition high-frequency detail/clarity, 0..4 (unlike most controls it goes up to 4, not 1). Raising it boosts presence and treble for crisper detail while leaving bass and low-mids unchanged. Default 1.8.",
     PARAM_FLOAT, 12, 0, 4, 1.8, 2, 0, nullptr, nullptr},
    {"LimiterLevel", "Limiter Level (0..1)", "0..1",
     "Sets the maximum gain reduction the limiter may apply, 0..1, and how slowly it recovers. 0 disables limiting even when LimiterEnable is on; higher values allow deeper attenuation and longer recovery (release is roughly 1 dB/s); 1 gives the strongest limiting. Default 0.75.",
     PARAM_FLOAT, 13, 0, 1, 0.75, 2, 0, nullptr, nullptr},
    {"InputGain", "Input Gain (linear gain)", "linear gain",
     "Input gain as a linear amplitude factor, 0..2. 1.0 = 0 dB (unity), 0 = mute, 2.0 = +6 dB. It scales the signal before the effects and therefore also drives TruBass and the limiter harder.",
     PARAM_FLOAT, 14, 0, 2, 1.0, 3, 0, nullptr, nullptr},
    {"OutputGain", "Output Gain (linear gain)", "linear gain",
     "Output gain as a linear amplitude factor, 0..2. 1.0 = 0 dB (unity), 0 = mute, 2.0 = +6 dB. Applied after all effects and the limiter.",
     PARAM_FLOAT, 15, 0, 2, 1.0, 3, 0, nullptr, nullptr}};

/* ------------------------------------------------------------------ */
/* Engine 1: SRS Headphone 360 (SRSHP360 / SRSHP64)                   */
/* ------------------------------------------------------------------ */

const int32_t kHp360InputModeValues[6] = {2, 6, 7, 8, 9, 10};
const char *const kHp360InputModeTexts[6] = {
    "2.0 stereo (default)",
    "5.1 surround",
    "6.1 surround",
    "7.1 surround",
    "Extended mode 9 (undocumented)",
    "Extended mode 10 (undocumented)"};

const ParamDef kHp360Params[] = {
    {"Enable", "Enable (on/off)", "on/off",
     "Master switch. Off is not a true dry bypass: the output becomes BypassGain times the input. Because BypassGain defaults to 0, switching Enable off normally produces silence; set BypassGain to 1.0 for unity-gain bypass.",
     PARAM_BOOL, 0, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"InputGain", "Input Gain (linear gain)", "linear gain",
     "Input gain as a linear amplitude factor, 0..1. 1.0 = 0 dB (unity), 0.5 = -6 dB, 0 = mute. There is no boost above unity.",
     PARAM_FLOAT, 1, 0, 1, 1.0, 3, 0, nullptr, nullptr},
    {"OutputGain", "Output Gain (linear gain)", "linear gain",
     "Output gain as a linear amplitude factor, 0..1. 1.0 = 0 dB (unity), 0.5 = -6 dB, 0 = mute. There is no boost above unity.",
     PARAM_FLOAT, 2, 0, 1, 1.0, 3, 0, nullptr, nullptr},
    {"BypassGain", "Bypass Gain (linear gain)", "linear gain",
     "Level of the dry input signal used when Enable is off, 0..1. 0 = silence (default), 0.5 = -6 dB, 1.0 = unity/true bypass. It has no effect while Enable is on.",
     PARAM_FLOAT, 3, 0, 1, 0.0, 3, 0, nullptr, nullptr},
    {"InputMode", "Input Mode (choice)", "choice",
     "Selects the input channel layout and processing matrix. 2.0 stereo (default) is the normal choice; 5.1/6.1/7.1 expect multichannel input and extended modes 9/10 are alternative layouts. This plugin only feeds a stereo L/R pair, so surround layouts leave the other channels silent and mostly change gain/attenuation; keep 2.0 for stereo playback.",
     PARAM_CHOICE, 4, 0, 5, 0, 0, 6, kHp360InputModeValues, kHp360InputModeTexts},
    {"TruBassEnable", "TruBass Enable (on/off)", "on/off",
     "Turns TruBass bass enhancement on or off. On adds deep-bass gain and bass harmonics for stronger low end; off greatly reduces bass boost.",
     PARAM_BOOL, 5, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"TruBassControl", "TruBass Control (0..1)", "0..1",
     "Adjusts TruBass intensity, 0..1. Higher values increase low-bass gain and harmonic enhancement; 0 effectively turns the bass enhancement down to minimum. Default 0.5.",
     PARAM_FLOAT, 6, 0, 1, 0.5, 2, 0, nullptr, nullptr},
    {"TruBassSpeakerSize", "TruBass Speaker Size (choice)", "choice",
     "TruBass speaker-size match, 40 Hz to 400 Hz. Small sizes emphasize deep sub-bass; large sizes move the bass/mid emphasis upward for smaller speakers.",
     PARAM_CHOICE, 7, 0, 7, 0, 0, 8, kValues0_7, kSpeakerTexts},
    {"HeadphoneEnable", "Headphone Mode (on/off)", "on/off",
     "Turns headphone-specific tuning on or off. On adds headphone spatialization with delayed early reflections around 20 ms and a strong high-frequency boost; off gives a flatter, much less spacious sound with less treble. Keep on for headphone listening.",
     PARAM_BOOL, 8, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"DefinitionEnable", "Definition Enable (on/off)", "on/off",
     "Turns Definition high-frequency detail enhancement on or off. On boosts presence and treble for sharper transients and clarity.",
     PARAM_BOOL, 9, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"DefinitionControl", "Definition Control (0..1)", "0..1",
     "Adjusts Definition intensity, 0..1. Higher values give more presence/treble detail and brightness; 0 leaves only minimal enhancement. Default 0.5.",
     PARAM_FLOAT, 10, 0, 1, 0.5, 2, 0, nullptr, nullptr},
    {"DialogClarityEnable", "Dialog Clarity Enable (on/off)", "on/off",
     "Turns Dialog Clarity speech enhancement on or off. On boosts midrange presence and treble so dialogue and vocals cut through more clearly.",
     PARAM_BOOL, 11, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"DialogClarityControl", "Dialog Clarity Control (0..1)", "0..1",
     "Adjusts Dialog Clarity intensity, 0..1. Higher values raise upper-mid/treble clarity for speech; 0 gives little or no boost. Default 0.5.",
     PARAM_FLOAT, 12, 0, 1, 0.5, 2, 0, nullptr, nullptr}};

/* ------------------------------------------------------------------ */
/* Engine 2: SRS TruSurround HD (SRSTSHD / SRSTSH64)                  */
/* ------------------------------------------------------------------ */

const int32_t kTsHdOutputs[2] = {3, 0x43};
const char *const kTsHdOutputModeTexts[2] = {"Stereo speakers", "Headphones"};

const char *const kTsHdInputModeTexts[12] = {
    "1/0.1",
    "2/0.1",
    "2/1.1",
    "2/2.1",
    "3/0.1",
    "3/1.1",
    "3/2.1 (default)",
    "3/3.1",
    "Lt/Rt matrix surround",
    "3/2.1 BS Digital",
    "Pro Logic II Music",
    "Circle Surround II"};

const int32_t kTsHdSrs3DModeValues[2] = {2, 3};
const char *const kTsHdSrs3DModeTexts[2] = {
    "Stereo",
    "Extreme"};

const ParamDef kTsHdParams[] = {
    {"OutputMode", "Output Mode (choice)", "choice",
     "Selects stereo speaker or headphone rendering. Both produce a stereo output; the choice changes the output tuning and mix used when folding the internal channels down to two channels.",
     PARAM_CHOICE, 0, 0, 1, 0, 0, 2, kTsHdOutputs, kTsHdOutputModeTexts},
    {"Enable", "Enable (on/off)", "on/off",
     "Master switch. Off is not a true dry bypass: output becomes BypassGain times the input. BypassGain defaults to 0.71 (about -2.97 dB), so bypass is still slightly attenuated; set BypassGain to 1.0 for unity-gain bypass.",
     PARAM_BOOL, 1, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"InputGain", "Input Gain (linear gain)", "linear gain",
     "Input gain as a linear amplitude factor, 0..1. 0.5 = -6 dB (default), 1.0 = 0 dB (unity), 0 = mute. There is no boost above unity.",
     PARAM_FLOAT, 2, 0, 1, 0.5, 3, 0, nullptr, nullptr},
    {"OutputGain", "Output Gain (linear gain)", "linear gain",
     "Output gain as a linear amplitude factor, 0..1. 1.0 = 0 dB (unity, default), 0.5 = -6 dB, 0 = mute. Applied to the final stereo output after processing.",
     PARAM_FLOAT, 3, 0, 1, 1.0, 3, 0, nullptr, nullptr},
    {"BypassGain", "Bypass Gain (linear gain)", "linear gain",
     "Dry-signal gain applied when Enable is off, 0..1. Default 0.71 is about -2.97 dB; set 1.0 for unity-gain bypass. No effect while Enable is on.",
     PARAM_FLOAT, 4, 0, 1, 0.71, 3, 0, nullptr, nullptr},
    {"InputMode", "Input Mode (choice)", "choice",
     "Selects the input channel layout and downmix/decoding matrix. Modes represent surround layouts (1/0.1, 2/0.1, 3/2.1, Lt/Rt, Pro Logic II, Circle Surround II, etc.); default 3/2.1 is the component default. This plugin supplies only a stereo L/R pair, so extra channels (center, LFE, surrounds) are silent here and many layout-dependent controls have little or no audible effect. Mode 2/0.1 is the only layout in which the embedded WOW HD limiter is active.",
     PARAM_CHOICE, 5, 0, 11, 6, 0, 12, kValues0_11, kTsHdInputModeTexts},
    {"SurroundLevelControl", "Surround Level (0..1)", "0..1",
     "Sets the level of the surround (rear) channels mixed into the stereo output, 0..1. It raises or lowers rear/surround content in multichannel layouts; with this plugin's stereo-only L/R input there are no surround channels, so it normally has no audible effect.",
     PARAM_FLOAT, 6, 0, 1, 0.5, 2, 0, nullptr, nullptr},
    {"TruBassFrontEnable", "TruBass Front Enable (on/off)", "on/off",
     "Turns TruBass low-frequency enhancement for the front channels on or off. It adds bass weight and low-frequency harmonics; in multichannel layouts it mainly drives the LFE/low-frequency content.",
     PARAM_BOOL, 7, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"TruBassFrontControl", "TruBass Front Control (0..1)", "0..1",
     "Adjusts front-channel TruBass intensity, 0..1. Higher values increase low-frequency and LFE level and bass harmonics; 0 minimizes the effect. Default 0.3.",
     PARAM_FLOAT, 8, 0, 1, 0.3, 2, 0, nullptr, nullptr},
    {"TruBassFrontSpeakerSize", "TruBass Front Speaker Size (choice)", "choice",
     "Matches front TruBass to speaker size, 40 Hz to 400 Hz. Smaller settings concentrate boost in deep bass; larger settings move the emphasis up into the low-mids.",
     PARAM_CHOICE, 9, 0, 7, 3, 0, 8, kValues0_7, kSpeakerTexts},
    {"TrubassSubwooferEnable", "TruBass Subwoofer Enable (on/off)", "on/off",
     "Turns the dedicated subwoofer TruBass stage on or off. This stage is intended for a separate subwoofer/LFE channel in multichannel playback; with this plugin's stereo L/R input and default modes it has no audible effect.",
     PARAM_BOOL, 10, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"TruBassSubwooferControl", "TruBass Subwoofer Control (0..1)", "0..1",
     "Sets subwoofer TruBass intensity, 0..1, for the dedicated LFE/subwoofer stage. This plugin feeds stereo L/R only, so the stage has no audible effect in default modes. Default 0.3.",
     PARAM_FLOAT, 11, 0, 1, 0.3, 2, 0, nullptr, nullptr},
    {"TruBassSubwooferSpeakerSize", "TruBass Subwoofer Size (choice)", "choice",
     "Selects the subwoofer size preset (0..4) for the dedicated LFE/subwoofer stage. This plugin feeds stereo L/R only, so the stage has no audible effect in default modes.",
     PARAM_CHOICE, 12, 0, 4, 0, 0, 5, kValues0_4, kSubwooferSizeTexts},
    {"TruBassSubwooferCrossover", "TruBass Subwoofer Crossover (choice)", "choice",
     "Sets the subwoofer crossover frequency (80, 120, 160 or 200 Hz) for the dedicated LFE/subwoofer stage. This plugin feeds stereo L/R only, so the stage has no audible effect in default modes.",
     PARAM_CHOICE, 13, 0, 3, 0, 0, 4, kValues0_3, kCrossoverTexts},
    {"DefinitionFrontEnable", "Definition Front Enable (on/off)", "on/off",
     "Turns front/presence Definition enhancement on or off. Definition boosts upper-mid and treble detail; in multichannel layouts it affects the center and surround high-frequency detail as well as the front channels.",
     PARAM_BOOL, 14, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"DefinitionFrontControl", "Definition Front Control (0..1)", "0..1",
     "Adjusts front Definition intensity, 0..1. Higher values add more presence and treble detail; 0 removes the boost. Default 0.3.",
     PARAM_FLOAT, 15, 0, 1, 0.3, 2, 0, nullptr, nullptr},
    {"DefinitionCenterEnable", "Definition Center Enable (on/off)", "on/off",
     "Turns Definition high-frequency detail enhancement for the center channel on or off. Intended for center-channel dialogue/detail in multichannel layouts; with stereo-only input this control has no audible effect.",
     PARAM_BOOL, 16, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"DefinitionCenterControl", "Definition Center Control (0..1)", "0..1",
     "Adjusts center-channel Definition intensity, 0..1. Higher values add more presence/treble detail to center content; with stereo-only input this control has no audible effect. Default 0.3.",
     PARAM_FLOAT, 17, 0, 1, 0.3, 2, 0, nullptr, nullptr},
    {"DialogClarityEnable", "Dialog Clarity Enable (on/off)", "on/off",
     "Turns Dialog Clarity on or off. It boosts center-channel dialogue presence in the upper mids and treble; with this plugin's stereo L/R input and default layout where the center channel is silent, it normally has no audible effect.",
     PARAM_BOOL, 18, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"DialogClarityControl", "Dialog Clarity Control (0..1)", "0..1",
     "Adjusts Dialog Clarity intensity, 0..1, for center-channel dialogue. It becomes audible mainly with center-channel content in multichannel layouts; with stereo-only input it normally has no effect. Default 0.5.",
     PARAM_FLOAT, 19, 0, 1, 0.5, 2, 0, nullptr, nullptr},
    {"WOWHDSRS3DEnable", "WOW HD SRS 3D Enable (on/off)", "on/off",
     "Turns the embedded WOW HD SRS 3D spatial stage on or off. In this plugin it is audible only in certain InputMode paths such as 2/0.1, where it widens side/anti-phase content; in the default 3/2.1 mode it has no measurable effect.",
     PARAM_BOOL, 20, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"WOWHDSRS3DMode", "WOW HD SRS 3D Mode (choice)", "choice",
     "Selects Stereo or Extreme for the embedded WOW HD SRS 3D stage. Extreme uses a wider side-enhancement topology. In this plugin the embedded stage has no audible effect in the default InputMode; it is mainly used by the 2/0.1 path.",
     PARAM_CHOICE, 21, 0, 1, 0, 0, 2, kTsHdSrs3DModeValues, kTsHdSrs3DModeTexts},
    {"WOWHDSRS3DSpaceControl", "WOW HD SRS 3D Space (0..1)", "0..1",
     "Sets spatial width (side level) for the embedded WOW HD SRS 3D stage, 0..1. Higher values widen the image. It has no audible effect in the default InputMode and stereo-only setup. Default 0.8.",
     PARAM_FLOAT, 22, 0, 1, 0.8, 2, 0, nullptr, nullptr},
    {"WOWHDSRS3DCenterControl", "WOW HD SRS 3D Center (0..1)", "0..1",
     "Sets center/lead level for the embedded WOW HD SRS 3D stage, 0..1. Higher values keep more centered content. It has no audible effect in the default InputMode and stereo-only setup. Default 0.5.",
     PARAM_FLOAT, 23, 0, 1, 0.5, 2, 0, nullptr, nullptr},
    {"WOWHDSRS3DHighBitRate", "WOW HD High Bit Rate (on/off)", "on/off",
     "Toggles the embedded WOW HD high-bitrate mode for high-frequency detail. Its effect is subtle; in the default InputMode and stereo-only setup it has no measurable effect.",
     PARAM_BOOL, 24, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"WOWHDFOCUSEnable", "WOW HD Focus Enable (on/off)", "on/off",
     "Turns the embedded WOW HD Focus presence boost on or off. Focus raises midrange/treble detail; in this plugin it is audible in the 2/0.1 InputMode path and has no measurable effect in the default mode.",
     PARAM_BOOL, 25, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"WOWHDFOCUSControl", "WOW HD Focus Control (0..1)", "0..1",
     "Adjusts the embedded WOW HD Focus intensity, 0..1. Higher values add more midrange/treble presence. Audible in the 2/0.1 InputMode path; no measurable effect in the default mode. Default 0.4.",
     PARAM_FLOAT, 26, 0, 1, 0.4, 2, 0, nullptr, nullptr},
    {"WOWHDLimiterEnable", "WOW HD Limiter Enable (on/off)", "on/off",
     "Turns the embedded WOW HD slow-release limiter on or off. In this plugin it is active only in the 2/0.1 InputMode path; the default 3/2.1 stereo mode is not limited. When active it reduces loud peaks smoothly rather than hard clipping.",
     PARAM_BOOL, 27, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"WOWHDLimiterControl", "WOW HD Limiter Control (0..1)", "0..1",
     "Sets the embedded WOW HD limiter strength, 0..1, allowing deeper gain reduction and slower recovery as it increases; 0 effectively disables it. Active only in the 2/0.1 InputMode path. Default 0.75.",
     PARAM_FLOAT, 28, 0, 1, 0.75, 2, 0, nullptr, nullptr}};

/* ------------------------------------------------------------------ */
/* Engine 3: SRS TruSurround XT block entry (SRSTSXT / SRSTSX64)      */
/* ------------------------------------------------------------------ */

const char *const kTsXtModeTexts[12] = {
    "1/0 mono",
    "2/0 stereo",
    "2/1 stereo + surround",
    "2/2 stereo + dual surround",
    "3/0 L/C/R",
    "3/1 L/C/R + surround (default)",
    "3/2 L/C/R + dual surround",
    "3/3 L/C/R + triple surround",
    "Passive matrix",
    "3/2 BS Digital",
    "Pro Logic II Music",
    "Circle Surround II"};

const ParamDef kTsXtParams[] = {
    {"TruSurroundMode", "TruSurround Mode (choice)", "choice",
     "Selects how the seven TruSurround input slots are interpreted and mixed down to stereo. This is a layout/matrix choice, not surround intensity: the default 3/1 mode gives the full TruSurround tuning; some other modes expect extra channels (center/surround/LFE) that are silent with this plugin's stereo L/R feed, changing gain and tone (1/0 mono can mute stereo input). Keep 3/1 for normal stereo playback.",
     PARAM_CHOICE, 0, 0, 11, 5, 0, 12, kValues0_11, kTsXtModeTexts},
    {"TSEnable", "TruSurround Enable (on/off)", "on/off",
     "Turns TruSurround processing on or off. Off is not a dry bypass: it switches to a simple fixed matrix with changed gain (about +7.6 dB in the default mode) and no enhanced surround, so the output is not the original stereo signal.",
     PARAM_BOOL, 1, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"DialogClarityEnable", "Dialog Clarity Enable (on/off)", "on/off",
     "Turns Dialog Clarity (Focus) on or off. It boosts upper-mid and treble presence (roughly 300 Hz and up) for clearer dialogue and vocals; bass is largely unchanged.",
     PARAM_BOOL, 2, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"DialogClarityLevel", "Dialog Clarity Level (0..1)", "0..1",
     "Adjusts Dialog Clarity intensity, 0..1. Higher values raise midrange/treble presence for speech and vocals; 0 minimizes the boost. Default 0.5.",
     PARAM_FLOAT, 3, 0, 1, 0.5, 2, 0, nullptr, nullptr},
    {"TBEnable", "TruBass Enable (on/off)", "on/off",
     "Turns TruBass bass enhancement on or off. On adds low-bass gain and bass harmonics for fuller bass on small speakers; off reduces bass boost and removes the harmonic effect.",
     PARAM_BOOL, 4, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"TBLevel", "TruBass Level (0..1)", "0..1",
     "Adjusts TruBass intensity, 0..1. Higher values increase low-bass gain and harmonic content; 0 minimizes bass enhancement. Default 0.5.",
     PARAM_FLOAT, 5, 0, 1, 0.5, 2, 0, nullptr, nullptr},
    {"TBSpeakerSize", "TruBass Speaker Size (choice)", "choice",
     "TruBass speaker-size match, 40 Hz to 400 Hz. Small sizes emphasize deep bass; large sizes shift the bass peak upward into the low-mids for smaller speakers.",
     PARAM_CHOICE, 6, 0, 7, 0, 0, 8, kValues0_7, kSpeakerTexts},
    {"MatrixDecode", "Matrix Decode (on/off)", "on/off",
     "Enables the enhanced side/bass matrix decode path. On (default) applies the full M/S matrix and filtering for surround width and bass; Off falls back to a simple stereo matrix with much lower, flat gain (about -11 dB) and no enhanced bass.",
     PARAM_BOOL, 8, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"Headphone", "Headphone Mode (on/off)", "on/off",
     "Selects headphone output tuning. It subtly adjusts the side/anti-phase response and crossover; the centered response is unchanged, so the audible difference is small.",
     PARAM_BOOL, 9, 0, 1, 0, 0, 0, nullptr, nullptr},
    {"OutputGain", "Output Gain (dB)", "dB",
     "Output gain in dB (0 dB = unity, range 0..9 dB). In this TruSurround XT block entry the value is stored, but it has no audible effect on the output; use InputGain or the host's fader instead.",
     PARAM_FLOAT_DB, 10, 0, 9, 1.0, 2, 0, nullptr, nullptr},
    {"InputGain", "Input Gain (dB)", "dB",
     "Input gain in dB (0 dB = unity, range 0..6 dB), applied as 10^(dB/20). This is the effective gain control for this engine; the default +1 dB gives a slight boost.",
     PARAM_FLOAT_DB, 11, 0, 6, 1.0, 2, 0, nullptr, nullptr}};

/* ------------------------------------------------------------------ */
/* Engine 4: SRS WOW XT (COM_WOWXT, 32-bit only)                      */
/* ------------------------------------------------------------------ */

const char *const kWowXtSrs3DModeTexts[5] = {
    "Mono input / stereo output",
    "Single speaker",
    "Stereo (default)",
    "MegaWide",
    "Extreme"};

const char *const kWowXtOutputTexts[2] = {
    "Speaker",
    "Headphone"};

const ParamDef kWowXtParams[] = {
    {"Enable", "Enable (on/off)", "on/off",
     "Master switch. Off passes the stereo input through unchanged (dry bypass).",
     PARAM_BOOL, 0, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"InputGain", "Input Gain (linear gain)", "linear gain",
     "Input gain as a linear amplitude factor, 0..1. 1.0 = 0 dB (unity), 0.5 = -6 dB, 0 = mute; there is no boost above unity.",
     PARAM_FLOAT, 1, 0, 1, 1.0, 3, 0, nullptr, nullptr},
    {"OutputGain", "Output Gain (linear gain)", "linear gain",
     "Output gain as a linear amplitude factor, 0..1. 1.0 = 0 dB (unity), 0.5 = -6 dB, 0 = mute; there is no boost above unity.",
     PARAM_FLOAT, 2, 0, 1, 1.0, 3, 0, nullptr, nullptr},
    {"SRSEnable", "SRS 3D Enable (on/off)", "on/off",
     "Turns the SRS 3D spatial stage on or off. Off removes side/anti-phase enhancement while leaving centered bass and midrange mostly unchanged.",
     PARAM_BOOL, 4, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"SRSHeadphone", "SRS Output (choice)", "choice",
     "Selects speaker or headphone tuning for the SRS 3D stage; the difference is subtle and mainly affects side/anti-phase response.",
     PARAM_CHOICE, 5, 0, 1, 0, 0, 2, kValues0_1, kWowXtOutputTexts},
    {"SRS3DMode", "SRS 3D Mode (choice)", "choice",
     "Selects the SRS 3D matrix mode: mono input/stereo output folds L/R together, single speaker is narrowly focused, stereo is the normal cross-fed enhancement, and MegaWide/Extreme progressively widen side/anti-phase output.",
     PARAM_CHOICE, 6, 0, 4, 2, 0, 5, kValues0_4, kWowXtSrs3DModeTexts},
    {"SRS3DLevel", "SRS 3D Level (0..1)", "0..1",
     "Adjusts SRS 3D side/anti-phase enhancement, 0..1. Higher values widen the stereo image and emphasize anti-phase content; centered mono content is largely unchanged. Default 0.8.",
     PARAM_FLOAT, 7, 0, 1, 0.8, 2, 0, nullptr, nullptr},
    {"TruBassEnable", "TruBass Enable (on/off)", "on/off",
     "Turns TruBass bass enhancement on or off. On adds deep-bass gain and bass harmonics; off reduces low-frequency boost and removes the harmonic effect.",
     PARAM_BOOL, 8, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"TruBassSpeakerSize", "TruBass Speaker Size (choice)", "choice",
     "TruBass speaker-size match, 40 Hz to 400 Hz. Smaller sizes emphasize deep bass; larger sizes move the low/mid emphasis upward for smaller speakers.",
     PARAM_CHOICE, 9, 0, 7, 1, 0, 8, kValues0_7, kSpeakerTexts},
    {"TruBassLevel", "TruBass Level (0..1)", "0..1",
     "Adjusts TruBass intensity, 0..1. Higher values increase low-bass gain and harmonic content; 0 minimizes the effect. Default 0.6.",
     PARAM_FLOAT, 10, 0, 1, 0.6, 2, 0, nullptr, nullptr},
    {"TruBassTestModeEnable", "TruBass Test Mode (on/off)", "on/off",
     "Diagnostic TruBass test mode. When enabled it attenuates the bass boost (useful only for testing); leave off for normal listening.",
     PARAM_BOOL, 11, 0, 1, 0, 0, 0, nullptr, nullptr},
    {"FocusEnable", "Focus Enable (on/off)", "on/off",
     "Turns Focus on or off. Focus boosts midrange and treble presence (roughly 300 Hz and up) for clearer vocals and instruments; bass is largely unchanged.",
     PARAM_BOOL, 12, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"FocusLevel", "Focus Level (0..1)", "0..1",
     "Adjusts Focus presence boost, 0..1. Higher values lift midrange and treble for more forward detail. Default 0.5.",
     PARAM_FLOAT, 13, 0, 1, 0.5, 2, 0, nullptr, nullptr},
    {"LimiterEnable", "Limiter Enable (on/off)", "on/off",
     "Turns the slow-release limiter on or off. It smoothly reduces gain on loud peaks; it is not a hard clipper. Set LimiterLevel to 0 to make it effectively inactive.",
     PARAM_BOOL, 14, 0, 1, 1, 0, 0, nullptr, nullptr},
    {"LimiterLevel", "Limiter Level (0..1)", "0..1",
     "Sets the maximum gain reduction the limiter may apply, 0..1, and its recovery time. 0 disables limiting; higher values allow deeper attenuation and slower recovery. Default 0.75.",
     PARAM_FLOAT, 15, 0, 1, 0.75, 2, 0, nullptr, nullptr}};

/* ------------------------------------------------------------------ */
/* Engine definitions                                                 */
/* ------------------------------------------------------------------ */

#define SRS_COUNTOF(a) (static_cast<int>(sizeof(a) / sizeof((a)[0])))

const EngineDef kEngines[ENGINE_COUNT] = {
    {ENGINE_WOWHD, "wowhd", "SRS WOW HD", "SRS WOW HD",
     "Engines/SRS WOW HD - stereo 3D, TruBass, Focus, Definition, limiter",
     "Consumer stereo enhancement from the Realtek SRS WOW HD components (SRSWOW/SRSWOW64). Stereo in/out; combines SRS 3D, TruBass bass enhancement, Focus, Definition, limiter and linear input/output gain.",
     "SRSWOW.dll", "SRSWOW64.dll",
     "{BA671804-F70B-4BC4-AB81-FD8CA07ECE62}",
     "{38EF59A8-DD37-403A-8E82-78C0C1890BCD}", false, true,
     SRS_COUNTOF(kWowHdParams), kWowHdParams},

    {ENGINE_HP360, "hp360", "SRS Headphone 360", "SRS Headphone 360",
     "Engines/SRS Headphone 360 - headphone spatial surround + TruBass",
     "Headphone-focused spatial surround processor (SRSHP360/SRSHP64) with SRS Headphone tuning, TruBass, Definition and Dialog Clarity. Stereo in/out; the component processes at most 128 frames per call, which the wrapper chunks automatically.",
     "SRSHP360.dll", "SRSHP64.dll",
     "{1F76D7C4-58D0-43B8-BFD9-29EB23C71F4B}",
     "{BE17DE0B-E83F-4D05-A685-601D8FBC41B0}", false, true,
     SRS_COUNTOF(kHp360Params), kHp360Params},

    {ENGINE_TSHD, "tshd", "SRS TruSurround HD", "SRS TruSurround HD",
     "Engines/SRS TruSurround HD - virtual surround with WOW HD controls",
     "TruSurround HD virtual-surround processor with embedded WOW HD controls (SRSTSHD/SRSTSH64, HD coclass). The plugin feeds a stereo pair and takes stereo output for speakers or headphones.",
     "SRSTSHD.dll", "SRSTSH64.dll",
     "{F5972329-BC50-4B55-9734-830FBF2DED93}",
     "{A3FD2F86-BE09-482C-859F-07D2D5650DD4}", false, true,
     SRS_COUNTOF(kTsHdParams), kTsHdParams},

    {ENGINE_TSXT, "tsxt", "SRS TruSurround XT", "SRS TruSurround XT (block)",
     "Engines/SRS TruSurround XT - virtual surround, Dialog Clarity, TruBass",
     "TruSurround XT virtual-surround processor using the fast block entry (SRSTSXT/SRSTSX64, 7 planar inputs to 2 outputs). The plugin drives planar slots 0/1 with stereo audio and zeroes the rest. Includes Dialog Clarity, TruBass, MatrixDecode, Headphone and dB input gain; OutputGain is exposed but has no audible effect in this entry.",
     "SRSTSXT.dll", "SRSTSX64.dll",
     "{3AD5DEB0-D8F8-424F-8391-8C7A257F6310}",
     "{05F63909-1DA5-4860-8A36-47A7C3D67254}", false, true,
     SRS_COUNTOF(kTsXtParams), kTsXtParams},

    {ENGINE_WOWXT, "wowxt", "SRS WOW XT (COM_WOWXT)", "SRS WOW XT (32-bit)",
     "Engines/SRS WOW XT - legacy 3D, TruBass, Focus, limiter (32-bit engine)",
     "Legacy 2004 SRS WOW XT 2.1 engine (COM_WOWXT.dll, 32-bit only): SRS 3D modes, TruBass, Focus, limiter and linear gains. Disabled; retained for state compatibility.",
     "COM_WOWXT.dll", "",
     "{6968C385-E191-4C34-8EC1-072732312BC6}",
     "{8350FC61-8C5E-414B-B357-2A5C51F5AE67}", true, false,
     SRS_COUNTOF(kWowXtParams), kWowXtParams}};

#undef SRS_COUNTOF

srs_engine_meta_t g_engine_meta[ENGINE_COUNT];
srs_param_meta_t g_param_meta[ENGINE_COUNT][kMaxEngineParams];
bool g_tables_ready = false;

} // namespace

void engine_tables_init() {
   if (g_tables_ready)
      return;
   for (int e = 0; e < ENGINE_COUNT; ++e) {
      const EngineDef &ed = kEngines[e];
      srs_engine_meta_t &em = g_engine_meta[e];
      em.index = static_cast<uint32_t>(e);
      em.id = ed.id;
      em.name = ed.name;
      em.short_name = ed.short_name;
      em.description = ed.description;
      em.win32_dll = ed.win32_dll;
      em.win64_dll = ed.win64_dll;
      em.clsid = ed.clsid;
      em.iid = ed.iid;
      em.requires_32bit = ed.requires_32bit ? 1u : 0u;
      em.param_count = static_cast<uint32_t>(ed.param_count);
      for (int i = 0; i < ed.param_count && i < kMaxEngineParams; ++i) {
         const ParamDef &pd = ed.params[i];
         srs_param_meta_t &pm = g_param_meta[e][i];
         pm.engine = static_cast<uint32_t>(e);
         pm.engine_index = static_cast<uint32_t>(i);
         pm.id = param_id(e, i);
         pm.clap_name = pd.clap_name;
         pm.display_name = pd.display_name;
         pm.unit = pd.unit;
         pm.description = pd.description;
         pm.kind = static_cast<uint32_t>(pd.kind);
         pm.prop_index = pd.prop;
         pm.min_value = pd.min_value;
         pm.max_value = pd.max_value;
         pm.default_value = pd.default_value;
         pm.choice_count = static_cast<uint32_t>(pd.choice_count);
         pm.choice_values = pd.choice_values;
         pm.choice_texts = pd.choice_texts;
      }
   }
   g_tables_ready = true;
}

int engine_count() { return ENGINE_COUNT; }

const EngineDef *engine_def(int engine) {
   if (engine < 0 || engine >= ENGINE_COUNT)
      return nullptr;
   return &kEngines[engine];
}

bool engine_available(int engine) {
   const EngineDef *ed = engine_def(engine);
   return ed && ed->available;
}

int last_available_engine() {
   for (int e = ENGINE_COUNT - 1; e >= 0; --e)
      if (kEngines[e].available)
         return e;
   return ENGINE_WOWHD;
}

clap_id param_id(int engine, int index) {
   return static_cast<clap_id>(kParamIdBase + engine * kParamIdStride + index);
}

const ParamDef *param_def(int engine, int index) {
   const EngineDef *ed = engine_def(engine);
   if (!ed || index < 0 || index >= ed->param_count)
      return nullptr;
   return &ed->params[index];
}

bool find_param_def(clap_id id, int *engine, int *index) {
   if (id < kParamIdBase)
      return false;
   uint32_t off = static_cast<uint32_t>(id - kParamIdBase);
   int e = static_cast<int>(off / kParamIdStride);
   int i = static_cast<int>(off % kParamIdStride);
   const ParamDef *pd = param_def(e, i);
   if (!pd)
      return false;
   if (engine)
      *engine = e;
   if (index)
      *index = i;
   return true;
}

int default_engine_for_param(clap_id id) {
   if (id == kEngineParamId)
      return ENGINE_WOWHD;
   int e = -1, i = -1;
   if (find_param_def(id, &e, &i))
      return e;
   return -1;
}

double clamp_param_value(const ParamDef &def, double value) {
   if (!(value >= def.min_value))
      return def.min_value;
   if (value > def.max_value)
      return def.max_value;
   if (def.kind == PARAM_BOOL) {
      if (!(value >= 0.5)) /* also catches NaN */
         return 0.0;
      return 1.0;
   }
   if (def.kind == PARAM_CHOICE) {
      int idx = static_cast<int>(std::floor(value + 0.5));
      if (idx < 0)
         idx = 0;
      if (idx >= def.choice_count)
         idx = def.choice_count - 1;
      return static_cast<double>(idx);
   }
   if (!(value >= def.min_value))
      return def.min_value;
   if (value > def.max_value)
      return def.max_value;
   return value;
}

double default_param_value(const ParamDef &def) {
   return clamp_param_value(def, def.default_value);
}

int choice_prop_value(const ParamDef &def, double clap_value) {
   int idx = static_cast<int>(std::floor(clap_value + 0.5));
   if (idx < 0)
      idx = 0;
   if (idx >= def.choice_count)
      idx = def.choice_count - 1;
   return def.choice_values[idx];
}

float float_prop_value(const ParamDef &def, double clap_value) {
   double v = clamp_param_value(def, clap_value);
   return static_cast<float>(v);
}

void format_param_value(const ParamDef &def, double value, char *out, size_t out_size) {
   if (!out || out_size == 0)
      return;
   switch (def.kind) {
   case PARAM_BOOL:
      std::snprintf(out, out_size, "%s", value >= 0.5 ? "On" : "Off");
      return;
   case PARAM_CHOICE: {
      int idx = static_cast<int>(std::floor(value + 0.5));
      if (idx < 0)
         idx = 0;
      if (idx >= def.choice_count)
         idx = def.choice_count - 1;
      std::snprintf(out, out_size, "%d = %s", def.choice_values[idx],
                    def.choice_texts ? def.choice_texts[idx] : "");
      return;
   }
   case PARAM_FLOAT:
      if (std::strcmp(def.unit, "linear gain") == 0) {
         double v = clamp_param_value(def, value);
         if (v <= 0.0)
            std::snprintf(out, out_size, "%.3f (linear, -inf dB)", v);
         else
            std::snprintf(out, out_size, "%.3f (linear, %+.2f dB)", v,
                          20.0 * std::log10(v));
      } else if (std::strcmp(def.unit, "0..1") == 0 || std::strcmp(def.unit, "0..4") == 0) {
         std::snprintf(out, out_size, "%.2f (%s)", clamp_param_value(def, value), def.unit);
      } else if (def.unit && def.unit[0]) {
         std::snprintf(out, out_size, "%.*f %s", def.decimals,
                       clamp_param_value(def, value), def.unit);
      } else {
         std::snprintf(out, out_size, "%.*f", def.decimals,
                       clamp_param_value(def, value));
      }
      return;
   case PARAM_FLOAT_DB: {
      double db = clamp_param_value(def, value);
      std::snprintf(out, out_size, "%.2f dB (x%.3f)", db, std::pow(10.0, db / 20.0));
      return;
   }
   }
   out[0] = '\0';
}

const srs_engine_meta_t *meta_engine(uint32_t index) {
   if (index >= ENGINE_COUNT)
      return nullptr;
   return &g_engine_meta[index];
}

const srs_param_meta_t *meta_param(uint32_t engine, uint32_t index) {
   if (engine >= ENGINE_COUNT || index >= static_cast<uint32_t>(kEngines[engine].param_count))
      return nullptr;
   return &g_param_meta[engine][index];
}

} // namespace srs
