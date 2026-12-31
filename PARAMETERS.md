# SRS 参数表

引擎选择器 ID 1，取值 0–3。索引 4（SRS WOW XT / COM_WOWXT）当前已禁用，不可选择，但参数仍保留以兼容旧工程。枚举使用从 0 开始的 CLAP 索引；prop 为 DLL 实际值。


## Engine 0: SRS WOW HD

Consumer stereo enhancement from the Realtek SRS WOW HD components (SRSWOW/SRSWOW64). Stereo in/out; combines SRS 3D, TruBass bass enhancement, Focus, Definition, limiter and linear input/output gain.

| ID | 参数 | 范围 | 默认 | 说明 |
|---:|---|---|---:|---|
| 1000 | Enable (on/off) | [0,1] | 1 | Master switch. On enables the full SRS WOW HD chain; Off passes the stereo input through unchanged at unity gain.
| 1001 | SRS 3D Enable (on/off) | [0,1] | 1 | Turns the SRS 3D spatial stage on or off. When off, the side/anti-phase component is no longer widened or emphasized, so the stereo image becomes narrower while centered bass and midrange remain mostly unchanged.
| 1002 | Limiter Enable (on/off) | [0,1] | 1 | Turns the slow-release output limiter on or off. The limiter smoothly reduces gain on loud peaks to prevent excessive output; it is not a hard clipper, so output can still exceed 1.0. Set LimiterLevel to 0 to make it effectively inactive.
| 1003 | High Bit Rate (on/off) | [0,1] | 1 | High-bitrate / high-frequency detail mode. Intended to preserve more high-frequency detail on bright material; its audible effect is subtle, mainly a small change in side/anti-phase high-frequency response.
| 1004 | TruBass Speaker Size (choice) | [0,7] | 1 | TruBass speaker-size match, 40 Hz to 400 Hz. Smaller sizes concentrate the boost in deep bass; larger sizes shift the low-frequency emphasis upward into the low-mids to match smaller speakers.<br>0=40 Hz (smallest)(prop 0) 1=60 Hz(prop 1) 2=100 Hz(prop 2) 3=150 Hz(prop 3) 4=200 Hz(prop 4) 5=250 Hz(prop 5) 6=300 Hz(prop 6) 7=400 Hz (largest)(prop 7)
| 1005 | SRS Speaker Size (choice) | [0,1] | 0 | Chooses speaker or headphone tuning for the SRS 3D stage, adjusting the spatial matrix for the intended playback transducers.<br>0=Speaker(prop 0) 1=Headphone(prop 1)
| 1006 | SRS Mode (choice) | [0,3] | 2 | Selects the SRS 3D stereo matrix topology. Mono input folds L/R together for a strong centered image with no side (anti-phase) output; Single speaker uses a narrow single-speaker layout; Stereo is the normal cross-fed stereo enhancement; Extreme gives the widest side/anti-phase enhancement.<br>0=Mono input / stereo output(prop 0) 1=Single speaker(prop 1) 2=Stereo (default)(prop 2) 3=Extreme(prop 3)
| 1007 | Focus Level (0..1) | [0,1] | 0.43 | Adjusts Focus presence boost, 0..1. It lifts midrange and treble (roughly 300 Hz and up) to make vocals and instruments more forward; bass is largely unaffected. Default 0.43.
| 1008 | Center Level (0..1) | [0,1] | 0.64 | Controls how much of the in-phase center (vocal/lead) signal is kept. Lowering it strongly attenuates centered content (near 0 it almost removes it) while leaving side/anti-phase content intact; raising it boosts the center and presence range. Default 0.64.
| 1009 | Space Level (0..1) | [0,1] | 1 | Controls spatial width by adjusting the side/difference (L-R) signal. 0 removes nearly all side content and collapses the stereo image while leaving centered (L=R) material unchanged; 1.0 gives full wide 3D enhancement. Default 1.0.
| 1010 | TruBass Level (0..1) | [0,1] | 0.74 | Adjusts TruBass bass enhancement, 0..1. TruBass adds low-bass gain and generates bass harmonics so deep bass is audible on small speakers; 0 turns the effect off and 1 gives maximum. Default 0.74.
| 1011 | Definition Level (0..4) | [0,4] | 1.8 | Adjusts Definition high-frequency detail/clarity, 0..4 (unlike most controls it goes up to 4, not 1). Raising it boosts presence and treble for crisper detail while leaving bass and low-mids unchanged. Default 1.8.
| 1012 | Limiter Level (0..1) | [0,1] | 0.75 | Sets the maximum gain reduction the limiter may apply, 0..1, and how slowly it recovers. 0 disables limiting even when LimiterEnable is on; higher values allow deeper attenuation and longer recovery (release is roughly 1 dB/s); 1 gives the strongest limiting. Default 0.75.
| 1013 | Input Gain (linear gain) | [0,2] | 1 | Input gain as a linear amplitude factor, 0..2. 1.0 = 0 dB (unity), 0 = mute, 2.0 = +6 dB. It scales the signal before the effects and therefore also drives TruBass and the limiter harder.
| 1014 | Output Gain (linear gain) | [0,2] | 1 | Output gain as a linear amplitude factor, 0..2. 1.0 = 0 dB (unity), 0 = mute, 2.0 = +6 dB. Applied after all effects and the limiter.

## Engine 1: SRS Headphone 360

Headphone-focused spatial surround processor (SRSHP360/SRSHP64) with SRS Headphone tuning, TruBass, Definition and Dialog Clarity. Stereo in/out; the component processes at most 128 frames per call, which the wrapper chunks automatically.

| ID | 参数 | 范围 | 默认 | 说明 |
|---:|---|---|---:|---|
| 1100 | Enable (on/off) | [0,1] | 1 | Master switch. Off is not a true dry bypass: the output becomes BypassGain times the input. Because BypassGain defaults to 0, switching Enable off normally produces silence; set BypassGain to 1.0 for unity-gain bypass.
| 1101 | Input Gain (linear gain) | [0,1] | 1 | Input gain as a linear amplitude factor, 0..1. 1.0 = 0 dB (unity), 0.5 = -6 dB, 0 = mute. There is no boost above unity.
| 1102 | Output Gain (linear gain) | [0,1] | 1 | Output gain as a linear amplitude factor, 0..1. 1.0 = 0 dB (unity), 0.5 = -6 dB, 0 = mute. There is no boost above unity.
| 1103 | Bypass Gain (linear gain) | [0,1] | 0 | Level of the dry input signal used when Enable is off, 0..1. 0 = silence (default), 0.5 = -6 dB, 1.0 = unity/true bypass. It has no effect while Enable is on.
| 1104 | Input Mode (choice) | [0,5] | 0 | Selects the input channel layout and processing matrix. 2.0 stereo (default) is the normal choice; 5.1/6.1/7.1 expect multichannel input and extended modes 9/10 are alternative layouts. This plugin only feeds a stereo L/R pair, so surround layouts leave the other channels silent and mostly change gain/attenuation; keep 2.0 for stereo playback.<br>0=2.0 stereo (default)(prop 2) 1=5.1 surround(prop 6) 2=6.1 surround(prop 7) 3=7.1 surround(prop 8) 4=Extended mode 9 (undocumented)(prop 9) 5=Extended mode 10 (undocumented)(prop 10)
| 1105 | TruBass Enable (on/off) | [0,1] | 1 | Turns TruBass bass enhancement on or off. On adds deep-bass gain and bass harmonics for stronger low end; off greatly reduces bass boost.
| 1106 | TruBass Control (0..1) | [0,1] | 0.5 | Adjusts TruBass intensity, 0..1. Higher values increase low-bass gain and harmonic enhancement; 0 effectively turns the bass enhancement down to minimum. Default 0.5.
| 1107 | TruBass Speaker Size (choice) | [0,7] | 0 | TruBass speaker-size match, 40 Hz to 400 Hz. Small sizes emphasize deep sub-bass; large sizes move the bass/mid emphasis upward for smaller speakers.<br>0=40 Hz (smallest)(prop 0) 1=60 Hz(prop 1) 2=100 Hz(prop 2) 3=150 Hz(prop 3) 4=200 Hz(prop 4) 5=250 Hz(prop 5) 6=300 Hz(prop 6) 7=400 Hz (largest)(prop 7)
| 1108 | Headphone Mode (on/off) | [0,1] | 1 | Turns headphone-specific tuning on or off. On adds headphone spatialization with delayed early reflections around 20 ms and a strong high-frequency boost; off gives a flatter, much less spacious sound with less treble. Keep on for headphone listening.
| 1109 | Definition Enable (on/off) | [0,1] | 1 | Turns Definition high-frequency detail enhancement on or off. On boosts presence and treble for sharper transients and clarity.
| 1110 | Definition Control (0..1) | [0,1] | 0.5 | Adjusts Definition intensity, 0..1. Higher values give more presence/treble detail and brightness; 0 leaves only minimal enhancement. Default 0.5.
| 1111 | Dialog Clarity Enable (on/off) | [0,1] | 1 | Turns Dialog Clarity speech enhancement on or off. On boosts midrange presence and treble so dialogue and vocals cut through more clearly.
| 1112 | Dialog Clarity Control (0..1) | [0,1] | 0.5 | Adjusts Dialog Clarity intensity, 0..1. Higher values raise upper-mid/treble clarity for speech; 0 gives little or no boost. Default 0.5.

## Engine 2: SRS TruSurround HD

TruSurround HD virtual-surround processor with embedded WOW HD controls (SRSTSHD/SRSTSH64, HD coclass). The plugin feeds a stereo pair and takes stereo output for speakers or headphones.

| ID | 参数 | 范围 | 默认 | 说明 |
|---:|---|---|---:|---|
| 1200 | Output Mode (choice) | [0,1] | 0 | Selects stereo speaker or headphone rendering. Both produce a stereo output; the choice changes the output tuning and mix used when folding the internal channels down to two channels.<br>0=Stereo speakers(prop 3) 1=Headphones(prop 67)
| 1201 | Enable (on/off) | [0,1] | 1 | Master switch. Off is not a true dry bypass: output becomes BypassGain times the input. BypassGain defaults to 0.71 (about -2.97 dB), so bypass is still slightly attenuated; set BypassGain to 1.0 for unity-gain bypass.
| 1202 | Input Gain (linear gain) | [0,1] | 0.5 | Input gain as a linear amplitude factor, 0..1. 0.5 = -6 dB (default), 1.0 = 0 dB (unity), 0 = mute. There is no boost above unity.
| 1203 | Output Gain (linear gain) | [0,1] | 1 | Output gain as a linear amplitude factor, 0..1. 1.0 = 0 dB (unity, default), 0.5 = -6 dB, 0 = mute. Applied to the final stereo output after processing.
| 1204 | Bypass Gain (linear gain) | [0,1] | 0.71 | Dry-signal gain applied when Enable is off, 0..1. Default 0.71 is about -2.97 dB; set 1.0 for unity-gain bypass. No effect while Enable is on.
| 1205 | Input Mode (choice) | [0,11] | 6 | Selects the input channel layout and downmix/decoding matrix. Modes represent surround layouts (1/0.1, 2/0.1, 3/2.1, Lt/Rt, Pro Logic II, Circle Surround II, etc.); default 3/2.1 is the component default. This plugin supplies only a stereo L/R pair, so extra channels (center, LFE, surrounds) are silent here and many layout-dependent controls have little or no audible effect. Mode 2/0.1 is the only layout in which the embedded WOW HD limiter is active.<br>0=1/0.1(prop 0) 1=2/0.1(prop 1) 2=2/1.1(prop 2) 3=2/2.1(prop 3) 4=3/0.1(prop 4) 5=3/1.1(prop 5) 6=3/2.1 (default)(prop 6) 7=3/3.1(prop 7) 8=Lt/Rt matrix surround(prop 8) 9=3/2.1 BS Digital(prop 9) 10=Pro Logic II Music(prop 10) 11=Circle Surround II(prop 11)
| 1206 | Surround Level (0..1) | [0,1] | 0.5 | Sets the level of the surround (rear) channels mixed into the stereo output, 0..1. It raises or lowers rear/surround content in multichannel layouts; with this plugin's stereo-only L/R input there are no surround channels, so it normally has no audible effect.
| 1207 | TruBass Front Enable (on/off) | [0,1] | 1 | Turns TruBass low-frequency enhancement for the front channels on or off. It adds bass weight and low-frequency harmonics; in multichannel layouts it mainly drives the LFE/low-frequency content.
| 1208 | TruBass Front Control (0..1) | [0,1] | 0.3 | Adjusts front-channel TruBass intensity, 0..1. Higher values increase low-frequency and LFE level and bass harmonics; 0 minimizes the effect. Default 0.3.
| 1209 | TruBass Front Speaker Size (choice) | [0,7] | 3 | Matches front TruBass to speaker size, 40 Hz to 400 Hz. Smaller settings concentrate boost in deep bass; larger settings move the emphasis up into the low-mids.<br>0=40 Hz (smallest)(prop 0) 1=60 Hz(prop 1) 2=100 Hz(prop 2) 3=150 Hz(prop 3) 4=200 Hz(prop 4) 5=250 Hz(prop 5) 6=300 Hz(prop 6) 7=400 Hz (largest)(prop 7)
| 1210 | TruBass Subwoofer Enable (on/off) | [0,1] | 1 | Turns the dedicated subwoofer TruBass stage on or off. This stage is intended for a separate subwoofer/LFE channel in multichannel playback; with this plugin's stereo L/R input and default modes it has no audible effect.
| 1211 | TruBass Subwoofer Control (0..1) | [0,1] | 0.3 | Sets subwoofer TruBass intensity, 0..1, for the dedicated LFE/subwoofer stage. This plugin feeds stereo L/R only, so the stage has no audible effect in default modes. Default 0.3.
| 1212 | TruBass Subwoofer Size (choice) | [0,4] | 0 | Selects the subwoofer size preset (0..4) for the dedicated LFE/subwoofer stage. This plugin feeds stereo L/R only, so the stage has no audible effect in default modes.<br>0=Size 0 (smallest)(prop 0) 1=Size 1(prop 1) 2=Size 2(prop 2) 3=Size 3(prop 3) 4=Size 4 (largest)(prop 4)
| 1213 | TruBass Subwoofer Crossover (choice) | [0,3] | 0 | Sets the subwoofer crossover frequency (80, 120, 160 or 200 Hz) for the dedicated LFE/subwoofer stage. This plugin feeds stereo L/R only, so the stage has no audible effect in default modes.<br>0=80 Hz(prop 0) 1=120 Hz(prop 1) 2=160 Hz(prop 2) 3=200 Hz(prop 3)
| 1214 | Definition Front Enable (on/off) | [0,1] | 1 | Turns front/presence Definition enhancement on or off. Definition boosts upper-mid and treble detail; in multichannel layouts it affects the center and surround high-frequency detail as well as the front channels.
| 1215 | Definition Front Control (0..1) | [0,1] | 0.3 | Adjusts front Definition intensity, 0..1. Higher values add more presence and treble detail; 0 removes the boost. Default 0.3.
| 1216 | Definition Center Enable (on/off) | [0,1] | 1 | Turns Definition high-frequency detail enhancement for the center channel on or off. Intended for center-channel dialogue/detail in multichannel layouts; with stereo-only input this control has no audible effect.
| 1217 | Definition Center Control (0..1) | [0,1] | 0.3 | Adjusts center-channel Definition intensity, 0..1. Higher values add more presence/treble detail to center content; with stereo-only input this control has no audible effect. Default 0.3.
| 1218 | Dialog Clarity Enable (on/off) | [0,1] | 1 | Turns Dialog Clarity on or off. It boosts center-channel dialogue presence in the upper mids and treble; with this plugin's stereo L/R input and default layout where the center channel is silent, it normally has no audible effect.
| 1219 | Dialog Clarity Control (0..1) | [0,1] | 0.5 | Adjusts Dialog Clarity intensity, 0..1, for center-channel dialogue. It becomes audible mainly with center-channel content in multichannel layouts; with stereo-only input it normally has no effect. Default 0.5.
| 1220 | WOW HD SRS 3D Enable (on/off) | [0,1] | 1 | Turns the embedded WOW HD SRS 3D spatial stage on or off. In this plugin it is audible only in certain InputMode paths such as 2/0.1, where it widens side/anti-phase content; in the default 3/2.1 mode it has no measurable effect.
| 1221 | WOW HD SRS 3D Mode (choice) | [0,1] | 0 | Selects Stereo or Extreme for the embedded WOW HD SRS 3D stage. Extreme uses a wider side-enhancement topology. In this plugin the embedded stage has no audible effect in the default InputMode; it is mainly used by the 2/0.1 path.<br>0=Stereo(prop 2) 1=Extreme(prop 3)
| 1222 | WOW HD SRS 3D Space (0..1) | [0,1] | 0.8 | Sets spatial width (side level) for the embedded WOW HD SRS 3D stage, 0..1. Higher values widen the image. It has no audible effect in the default InputMode and stereo-only setup. Default 0.8.
| 1223 | WOW HD SRS 3D Center (0..1) | [0,1] | 0.5 | Sets center/lead level for the embedded WOW HD SRS 3D stage, 0..1. Higher values keep more centered content. It has no audible effect in the default InputMode and stereo-only setup. Default 0.5.
| 1224 | WOW HD High Bit Rate (on/off) | [0,1] | 1 | Toggles the embedded WOW HD high-bitrate mode for high-frequency detail. Its effect is subtle; in the default InputMode and stereo-only setup it has no measurable effect.
| 1225 | WOW HD Focus Enable (on/off) | [0,1] | 1 | Turns the embedded WOW HD Focus presence boost on or off. Focus raises midrange/treble detail; in this plugin it is audible in the 2/0.1 InputMode path and has no measurable effect in the default mode.
| 1226 | WOW HD Focus Control (0..1) | [0,1] | 0.4 | Adjusts the embedded WOW HD Focus intensity, 0..1. Higher values add more midrange/treble presence. Audible in the 2/0.1 InputMode path; no measurable effect in the default mode. Default 0.4.
| 1227 | WOW HD Limiter Enable (on/off) | [0,1] | 1 | Turns the embedded WOW HD slow-release limiter on or off. In this plugin it is active only in the 2/0.1 InputMode path; the default 3/2.1 stereo mode is not limited. When active it reduces loud peaks smoothly rather than hard clipping.
| 1228 | WOW HD Limiter Control (0..1) | [0,1] | 0.75 | Sets the embedded WOW HD limiter strength, 0..1, allowing deeper gain reduction and slower recovery as it increases; 0 effectively disables it. Active only in the 2/0.1 InputMode path. Default 0.75.

## Engine 3: SRS TruSurround XT

TruSurround XT virtual-surround processor using the fast block entry (SRSTSXT/SRSTSX64, 7 planar inputs to 2 outputs). The plugin drives planar slots 0/1 with stereo audio and zeroes the rest. Includes Dialog Clarity, TruBass, MatrixDecode, Headphone and dB input gain; OutputGain is exposed but has no audible effect in this entry.

| ID | 参数 | 范围 | 默认 | 说明 |
|---:|---|---|---:|---|
| 1300 | TruSurround Mode (choice) | [0,11] | 5 | Selects how the seven TruSurround input slots are interpreted and mixed down to stereo. This is a layout/matrix choice, not surround intensity: the default 3/1 mode gives the full TruSurround tuning; some other modes expect extra channels (center/surround/LFE) that are silent with this plugin's stereo L/R feed, changing gain and tone (1/0 mono can mute stereo input). Keep 3/1 for normal stereo playback.<br>0=1/0 mono(prop 0) 1=2/0 stereo(prop 1) 2=2/1 stereo + surround(prop 2) 3=2/2 stereo + dual surround(prop 3) 4=3/0 L/C/R(prop 4) 5=3/1 L/C/R + surround (default)(prop 5) 6=3/2 L/C/R + dual surround(prop 6) 7=3/3 L/C/R + triple surround(prop 7) 8=Passive matrix(prop 8) 9=3/2 BS Digital(prop 9) 10=Pro Logic II Music(prop 10) 11=Circle Surround II(prop 11)
| 1301 | TruSurround Enable (on/off) | [0,1] | 1 | Turns TruSurround processing on or off. Off is not a dry bypass: it switches to a simple fixed matrix with changed gain (about +7.6 dB in the default mode) and no enhanced surround, so the output is not the original stereo signal.
| 1302 | Dialog Clarity Enable (on/off) | [0,1] | 1 | Turns Dialog Clarity (Focus) on or off. It boosts upper-mid and treble presence (roughly 300 Hz and up) for clearer dialogue and vocals; bass is largely unchanged.
| 1303 | Dialog Clarity Level (0..1) | [0,1] | 0.5 | Adjusts Dialog Clarity intensity, 0..1. Higher values raise midrange/treble presence for speech and vocals; 0 minimizes the boost. Default 0.5.
| 1304 | TruBass Enable (on/off) | [0,1] | 1 | Turns TruBass bass enhancement on or off. On adds low-bass gain and bass harmonics for fuller bass on small speakers; off reduces bass boost and removes the harmonic effect.
| 1305 | TruBass Level (0..1) | [0,1] | 0.5 | Adjusts TruBass intensity, 0..1. Higher values increase low-bass gain and harmonic content; 0 minimizes bass enhancement. Default 0.5.
| 1306 | TruBass Speaker Size (choice) | [0,7] | 0 | TruBass speaker-size match, 40 Hz to 400 Hz. Small sizes emphasize deep bass; large sizes shift the bass peak upward into the low-mids for smaller speakers.<br>0=40 Hz (smallest)(prop 0) 1=60 Hz(prop 1) 2=100 Hz(prop 2) 3=150 Hz(prop 3) 4=200 Hz(prop 4) 5=250 Hz(prop 5) 6=300 Hz(prop 6) 7=400 Hz (largest)(prop 7)
| 1307 | Matrix Decode (on/off) | [0,1] | 1 | Enables the enhanced side/bass matrix decode path. On (default) applies the full M/S matrix and filtering for surround width and bass; Off falls back to a simple stereo matrix with much lower, flat gain (about -11 dB) and no enhanced bass.
| 1308 | Headphone Mode (on/off) | [0,1] | 0 | Selects headphone output tuning. It subtly adjusts the side/anti-phase response and crossover; the centered response is unchanged, so the audible difference is small.
| 1309 | Output Gain (dB) | [0,9] | 1 | Output gain in dB (0 dB = unity, range 0..9 dB). In this TruSurround XT block entry the value is stored, but it has no audible effect on the output; use InputGain or the host's fader instead.
| 1310 | Input Gain (dB) | [0,6] | 1 | Input gain in dB (0 dB = unity, range 0..6 dB), applied as 10^(dB/20). This is the effective gain control for this engine; the default +1 dB gives a slight boost.

## Engine 4: SRS WOW XT (COM_WOWXT)

Legacy 2004 SRS WOW XT 2.1 engine (COM_WOWXT.dll, 32-bit only): SRS 3D modes, TruBass, Focus, limiter and linear gains. Disabled; retained for state compatibility.

| ID | 参数 | 范围 | 默认 | 说明 |
|---:|---|---|---:|---|
| 1400 | Enable (on/off) | [0,1] | 1 | Master switch. Off passes the stereo input through unchanged (dry bypass).
| 1401 | Input Gain (linear gain) | [0,1] | 1 | Input gain as a linear amplitude factor, 0..1. 1.0 = 0 dB (unity), 0.5 = -6 dB, 0 = mute; there is no boost above unity.
| 1402 | Output Gain (linear gain) | [0,1] | 1 | Output gain as a linear amplitude factor, 0..1. 1.0 = 0 dB (unity), 0.5 = -6 dB, 0 = mute; there is no boost above unity.
| 1403 | SRS 3D Enable (on/off) | [0,1] | 1 | Turns the SRS 3D spatial stage on or off. Off removes side/anti-phase enhancement while leaving centered bass and midrange mostly unchanged.
| 1404 | SRS Output (choice) | [0,1] | 0 | Selects speaker or headphone tuning for the SRS 3D stage; the difference is subtle and mainly affects side/anti-phase response.<br>0=Speaker(prop 0) 1=Headphone(prop 1)
| 1405 | SRS 3D Mode (choice) | [0,4] | 2 | Selects the SRS 3D matrix mode: mono input/stereo output folds L/R together, single speaker is narrowly focused, stereo is the normal cross-fed enhancement, and MegaWide/Extreme progressively widen side/anti-phase output.<br>0=Mono input / stereo output(prop 0) 1=Single speaker(prop 1) 2=Stereo (default)(prop 2) 3=MegaWide(prop 3) 4=Extreme(prop 4)
| 1406 | SRS 3D Level (0..1) | [0,1] | 0.8 | Adjusts SRS 3D side/anti-phase enhancement, 0..1. Higher values widen the stereo image and emphasize anti-phase content; centered mono content is largely unchanged. Default 0.8.
| 1407 | TruBass Enable (on/off) | [0,1] | 1 | Turns TruBass bass enhancement on or off. On adds deep-bass gain and bass harmonics; off reduces low-frequency boost and removes the harmonic effect.
| 1408 | TruBass Speaker Size (choice) | [0,7] | 1 | TruBass speaker-size match, 40 Hz to 400 Hz. Smaller sizes emphasize deep bass; larger sizes move the low/mid emphasis upward for smaller speakers.<br>0=40 Hz (smallest)(prop 0) 1=60 Hz(prop 1) 2=100 Hz(prop 2) 3=150 Hz(prop 3) 4=200 Hz(prop 4) 5=250 Hz(prop 5) 6=300 Hz(prop 6) 7=400 Hz (largest)(prop 7)
| 1409 | TruBass Level (0..1) | [0,1] | 0.6 | Adjusts TruBass intensity, 0..1. Higher values increase low-bass gain and harmonic content; 0 minimizes the effect. Default 0.6.
| 1410 | TruBass Test Mode (on/off) | [0,1] | 0 | Diagnostic TruBass test mode. When enabled it attenuates the bass boost (useful only for testing); leave off for normal listening.
| 1411 | Focus Enable (on/off) | [0,1] | 1 | Turns Focus on or off. Focus boosts midrange and treble presence (roughly 300 Hz and up) for clearer vocals and instruments; bass is largely unchanged.
| 1412 | Focus Level (0..1) | [0,1] | 0.5 | Adjusts Focus presence boost, 0..1. Higher values lift midrange and treble for more forward detail. Default 0.5.
| 1413 | Limiter Enable (on/off) | [0,1] | 1 | Turns the slow-release limiter on or off. It smoothly reduces gain on loud peaks; it is not a hard clipper. Set LimiterLevel to 0 to make it effectively inactive.
| 1414 | Limiter Level (0..1) | [0,1] | 0.75 | Sets the maximum gain reduction the limiter may apply, 0..1, and its recovery time. 0 disables limiting; higher values allow deeper attenuation and slower recovery. Default 0.75.
