# Third-party sources

These directories are vendored so the Windows CLAP and VST3 binaries can be
built offline with Zig and CMake.

| Directory | Source | Version / commit | License |
|---|---|---|---|
| `clap/` | https://github.com/free-audio/clap | 1.2.11 headers (already used by the wrapper) | MIT (header notices) |
| `clap-wrapper/` | https://github.com/free-audio/clap-wrapper | 0.18.0, `c3a2531a5e66572b4246fc64271e2103d0de37bb` | MIT (`clap-wrapper/LICENSE`) |
| `vst3sdk/` | https://github.com/steinbergmedia/vst3sdk | `v3.8.0_build_66` | MIT (`vst3sdk/LICENSE.txt`, `vst3sdk/public.sdk/LICENSE.txt`) |

## Local changes

- `clap/CMakeLists.txt`: added a minimal header-only CMake target so
  clap-wrapper can consume the vendored headers.
- `clap-wrapper`: stripped `.git`, tests and documentation; kept CMake files,
  headers, libraries and sources.
  - `src/detail/vst3/plugview.{h,cpp}`: added `PLUGIN_API` to
    `WrappedView::setContentScaleFactor` so the 32-bit Windows build has the
    same `__stdcall` calling convention as `IPlugViewContentScaleSupport`.
  - `src/detail/os/windows.cpp`: marked the helper window procedure with
    `CALLBACK` so it uses the Windows `__stdcall` convention on 32-bit builds.
  - `src/wrapasvst3.cpp`: removed an unconditional debug `fprintf(stderr, ...)`
    from `setupAudioBusses`.
- `vst3sdk`: kept `base/`, `pluginterfaces/`, `public.sdk/source/`, top-level
  `CMakeLists.txt` (read for the version string) and license texts; removed
  samples, tutorials, documentation, VSTGUI and submodule metadata.

The CLAP and VST3 wrapper binaries link these sources statically.
