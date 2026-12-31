# SRSWOW Wrapper

> [!NOTE]
> This project is 100% AI-generated, but it works pretty well. Enjoy it.

An unofficial, experimental Windows audio effect wrapper for four SRS audio engines, available in **CLAP**, **VST3**, and **VST2 (2.4)** formats. All three formats share the same engine selection, 84 host parameters, state format, and Win32 editor.

Stereo in, stereo out, float32 processing. Sample rate follows the host.

Engine DLLs are loaded in-process from local paths; see [DLL loading](#dll-loading) for the load modes and the path approval rule. Only use DLLs from a source you trust and are licensed to use.

## Requirements

- Windows 7 SP1 + Universal CRT update (KB2999226) or newer Windows
- A host matching the plugin bitness:
  - `win32` for 32-bit hosts
  - `win64` for 64-bit hosts
- Access to the SRS engine DLLs: usually already installed with the Realtek HDA audio driver, or your own legally licensed DLLs placed in `engines/` (they are **not** included in the release packages)

## Build

Requirements: Bash, Python 3, [Zig](https://ziglang.org/) 0.17.1 (as C/C++ compiler), CMake ≥ 3.21, and Ninja. The build cross-compiles Windows binaries with Zig's bundled Clang/lld, so no MinGW or Visual Studio installation is needed. Building does not require any SRS engine DLLs.

```sh
ZIG=/path/to/zig scripts/build.sh
scripts/stage_dist.sh
```

`scripts/build.sh` builds both architectures (32-bit x86 targets Pentium 4/SSE2; 64-bit targets generic x86-64) with the Windows 7 target (`x86_64-windows.win7-gnu` / `x86-windows.win7-gnu`):

- `build/win32/` and `build/win64/`: `SRSWOW-Wrapper.clap`, `SRSWOW-Wrapper.vst3`, `SRSWOW-Wrapper.dll`
- `build/tests/`: `clap_probe32/64.exe`, `vst2_probe32/64.exe`, `vst3_probe32/64.exe`

`scripts/stage_dist.sh` assembles `dist/win32`, `dist/win64`, and the release zip files. It does not include SRS engine DLLs. For local testing only, `scripts/stage_test_engines.sh` copies the engine DLLs from `../RTKSRS` into `dist/win*/engines` (override the workspace location with `WORKSPACE=...`).

## Installation

| Format | File | Notes |
|---|---|---|
| CLAP | `SRSWOW-Wrapper.clap` | CLAP 1.2 |
| VST3 | `SRSWOW-Wrapper.vst3` | via `clap-wrapper` |
| VST2 | `SRSWOW-Wrapper.dll` | VST 2.4 |

Each plugin file is self-contained. Engine DLLs can come from an `engines/` folder next to the plugin or from the COM servers registered by the Realtek HDA driver (see [Engine DLLs](#engine-dlls)). If CLAP, VST3, and VST2 are scanned from different directories, give each directory its own copy of `engines/` (or configure the same load mode/path in each copy's INI file).

## Engines

Engine index `0` is the default. In the editor, **Engine** selects the active engine; the plugin stores each engine's parameters separately, so switching away and back preserves the previous settings.

| Index | Engine | Params | Notes |
|---:|---|---:|---|
| 0 | SRS WOW HD | 15 | Stereo widening, bass enhancement, Focus, Definition, limiter. Linear gain up to 2. |
| 1 | SRS Headphone 360 | 13 | Headphone spatial processing, bass and dialog enhancement. When Enable is off, output is BypassGain × input; BypassGain defaults to 0 (silence). |
| 2 | SRS TruSurround HD | 29 | Virtual surround plus WOW HD, speaker/headphone modes. When Enable is off, dry gain defaults to 0.71. |
| 3 | SRS TruSurround XT | 11 | Block interface with matrix decode, dialog clarity, bass enhancement. Gains are in dB; disabling TS is not a unity-gain bypass. |

`COM_WOWXT` (SRS WOW XT) is disabled and not included.

All host-visible parameters are always present: the Engine selector plus every parameter of every engine, 84 parameters total. Parameters belonging to inactive engines are still stored, automated, and saved. See [PARAMETERS.md](PARAMETERS.md) for the full list.

### DLL loading

Each engine can use one of three loading modes:

| Mode | Behavior |
|---|---|
| **Auto** | Direct-load the configured path; if empty, load the bundled DLL from `engines/`. If direct loading fails, fall back to COM (`CoCreateInstance`). |
| **Path only** | Direct-load the configured path, or the bundled DLL from `engines/` if the path is empty. Does not fall back to COM. |
| **COM only** | Only call `CoCreateInstance` on the engine's registered COM class. The path field is ignored; the engine must already be registered in the matching bitness. The plugin never writes the registry. |

### Engine DLLs

Release packages contain no SRS engine DLLs.

On most PCs with a Realtek HDA audio driver, these DLLs are already installed as part of the driver, and the driver registers the engine DLLs' COM servers for the OS architecture (64-bit COM on 64-bit Windows, 32-bit COM on 32-bit Windows). Because **Auto** falls back to COM when no DLL is found in `engines/`, the wrapper often works out of the box on these systems without copying any DLLs.

To provide the DLLs explicitly, put them in an `engines/` subdirectory next to the plugin files, using these exact names:

- 32-bit:
  - `engines/SRSWOW.dll`
  - `engines/SRSHP360.dll`
  - `engines/SRSTSHD.dll`
  - `engines/SRSTSXT.dll`
- 64-bit:
  - `engines/SRSWOW64.dll`
  - `engines/SRSHP64.dll`
  - `engines/SRSTSH64.dll`
  - `engines/SRSTSX64.dll`

The engine DLL bitness must match the host process. A mismatch fails to load (`LoadLibraryW` error 193). COM registration is also per architecture: a 32-bit host on 64-bit Windows cannot use the 64-bit COM server registered by the driver, so provide the 32-bit DLLs in `engines/` in that case. No registry entries are created by the plugin.

### Restored DLL paths and approval

Engine parameters, modes, and DLL paths are saved in host project state. As a safety measure, a DLL path restored from project state is only loaded if that exact path is already approved in the current plugin instance. A path is approved when it comes from the local `SRSWOW-Wrapper.ini` at startup, or when you click **Apply & Reload** for it in the editor.

If a restored path is not approved, the engine is unloaded, audio passes through dry, and **Status** shows:

```text
Review the restored DLL path and click Apply & Reload if trusted
```

The path appears in the **DLL path** field. If it is the DLL you want to use, click **Apply & Reload**; otherwise select the correct DLL or mode and then apply. The same check applies when you later switch to another engine whose path came from the project. Intended use is simply to avoid silently loading a different DLL path from a project file; only approve paths you recognize.

> [!NOTE]
> Some hosts, notably **EqualizerAPO**, create separate plugin instances for the editor window and for audio processing. Clicking **Apply & Reload** in the editor only approves the path in that editor instance; the processing instance still sees the restored path as unapproved, rejects it, and outputs dry audio while Status in the editor may look fine.
>
> As a workaround, configure the mode and path in `SRSWOW-Wrapper.ini` next to the plugin file. The INI is read and approved independently by every instance at startup, including the processing instance.

## The editor

- **Engine** dropdown selects the active engine immediately and reloads it.
- **Engine parameters** is a scrollable list of the active engine's parameters:
  - switches are checkboxes
  - choices are drop-down lists
  - numeric values are sliders with a value/unit readout
  - hover any label, control, or readout for a full description tooltip
- **Engine loading** configures how the active engine is loaded (see below). Changes take effect after **Apply & Reload**.
- **Status** shows where the active engine was loaded from and the engine DLL version, or the load error.

## Configuration file

Place a UTF-8 file named `SRSWOW-Wrapper.ini` next to the plugin file. The legacy name `SRSWOW-CLAP.ini` is also read if the new name is absent. Lines starting with `#` or `;` are comments. Keys are case-insensitive; whitespace around keys and values is ignored.

```ini
# Default engine (0..3)
engine=0

# Per-engine loading configuration (engine index 0..3)
mode.0=path
path.0=C:\Audio\SRS\SRSWOW64.dll
mode.1=com
```

- `engine` — initial active engine (`0`..`3`)
- `mode.N` — `auto`, `path` (aliases: `direct`, `dll`), or `com`
- `path.N` — absolute DLL path for engine `N`; leave empty to use `engines/`

Paths in the INI are pre-approved for that plugin instance. The plugin never writes this file; edit it manually and restart/reload the plugin. Project state overrides these settings when restored, subject to the path approval rule above.

## State and compatibility

Project state stores the active engine, all engine parameter values, and each engine's load mode and path. The state magic is `srswow-wrapper-state=1`. Invalid state is rejected without changing current values.

VST2 exposes all parameters as normalized `0..1` values; VST3/CLAP use the native parameter model. All formats share the same state data.

Load failure or a blocked (unapproved) path results in dry passthrough and an explanatory status message. The engine's own Enable behavior still applies when an engine is loaded (see the engine table above).

## Uninstall

Remove the plugin file(s), the `engines/` folder, and `SRSWOW-Wrapper.ini` from the plugin directory. The plugin does not write to the registry or elsewhere on disk.

## Disclaimer

This is an unofficial, experimental toy project and is not affiliated with, endorsed by, or supported by SRS Labs, DTS, Realtek, or any other rights holder. SRS, WOW HD, TruSurround, TruBass, and related names are trademarks of their respective owners. No SRS engine DLLs are distributed with this project; you are responsible for ensuring that any engine DLL you use is legally licensed and obtained from a trusted source.
