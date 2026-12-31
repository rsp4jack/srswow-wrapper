#!/usr/bin/env bash
# Build SRSWOW Wrapper and its VST3 wrapper (32-bit and 64-bit) with Zig.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ZIG="${ZIG:-$(command -v zig || true)}"
CMAKE="${CMAKE:-cmake}"
OUT="${OUT:-$ROOT/build}"

if [ ! -x "$ZIG" ]; then
   echo "error: Zig compiler not found at $ZIG (set ZIG=...)" >&2
   exit 1
fi
if ! command -v "$CMAKE" >/dev/null 2>&1; then
   echo "error: cmake not found (needed for the VST3 wrapper; set CMAKE=...)" >&2
   exit 1
fi
export ZIG

FLAGS=(
   -std=c++17 -O2 -fno-exceptions -fno-rtti
   -Wall -Wextra -Wno-unused-parameter
   "-I$ROOT/third_party/clap/include" "-I$ROOT/src"
)
VST3_FLAGS=(
   -std=c++17 -O2 -fno-exceptions -fno-rtti
   -Wall -Wextra -Wno-unused-parameter -Wno-format
   "-I$ROOT/third_party/clap/include" "-I$ROOT/src"
   "-I$ROOT/third_party/vst3sdk"
   "-I$ROOT/third_party/vst3sdk/public.sdk"
   "-I$ROOT/third_party/vst3sdk/pluginterfaces"
)
PLUGIN_SOURCES=(engine_tables engine plugin gui_win32)

build_plugin() {
   local arch="$1" target="$2"; shift 2
   local extra=("$@")
   local obj="$OUT/obj$arch"
   mkdir -p "$obj" "$OUT/win$arch"
   for f in "${PLUGIN_SOURCES[@]}"; do
      echo "[$arch] compile $f.cpp"
      "$ZIG" c++ -target "$target" "${extra[@]}" "${FLAGS[@]}" \
         -c "$ROOT/src/$f.cpp" -o "$obj/$f.o"
   done
   echo "[$arch] link SRSWOW-Wrapper.clap"
   "$ZIG" c++ -target "$target" "${extra[@]}" -shared \
      -Wl,/subsystem:windows \
      -o "$OUT/win$arch/SRSWOW-Wrapper.clap" \
      "$obj/engine_tables.o" "$obj/engine.o" \
      "$obj/plugin.o" "$obj/gui_win32.o" \
      -lole32 -luser32 -lgdi32 -lcomdlg32 -lcomctl32 -lversion
   python3 "$ROOT/scripts/patch_pe.py" "$OUT/win$arch/SRSWOW-Wrapper.clap"
}

build_vst2() {
   local arch="$1" target="$2"; shift 2
   local extra=("$@")
   local obj="$OUT/obj$arch"
   mkdir -p "$obj" "$OUT/win$arch"
   echo "[vst2-$arch] compile vst2_entry.cpp"
   "$ZIG" c++ -target "$target" "${extra[@]}" "${FLAGS[@]}" \
      -c "$ROOT/src/vst2_entry.cpp" -o "$obj/vst2_entry.o"
   echo "[vst2-$arch] link SRSWOW-Wrapper.dll"
   local def_arg
   if [ "$arch" = "32" ]; then
      def_arg="$ROOT/cmake/vst2-x86.def"
   else
      def_arg="$ROOT/cmake/vst2-x64.def"
   fi
   "$ZIG" c++ -target "$target" "${extra[@]}" -shared \
      -Wl,/subsystem:windows \
      -o "$OUT/win$arch/SRSWOW-Wrapper.dll" "$def_arg" \
      "$obj/engine_tables.o" "$obj/engine.o" \
      "$obj/plugin.o" "$obj/gui_win32.o" "$obj/vst2_entry.o" \
      -lole32 -luser32 -lgdi32 -lcomdlg32 -lcomctl32 -lversion
   python3 "$ROOT/scripts/patch_pe.py" "$OUT/win$arch/SRSWOW-Wrapper.dll"
}

build_vst3() {
   local arch="$1" target="$2"
   local bdir="$OUT/vst3-$arch"
   local gen=()
   if command -v ninja >/dev/null 2>&1; then
      gen=(-G Ninja)
   fi
   echo "[vst3-$arch] configure and build SRSWOW-Wrapper.vst3"
   "$CMAKE" -S "$ROOT" -B "$bdir" "${gen[@]}" \
      -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/zig-windows-toolchain.cmake" \
      -DZIG_TARGET="$target" -DCMAKE_BUILD_TYPE=Release \
      -DSRS_OUTPUT_DIR="$OUT/win$arch"
   "$CMAKE" --build "$bdir" --parallel "$(nproc 2>/dev/null || echo 4)"
   python3 "$ROOT/scripts/patch_pe.py" "$OUT/win$arch/SRSWOW-Wrapper.vst3"
}

build_probe() {
   local arch="$1" target="$2"; shift 2
   local extra=("$@")
   local obj="$OUT/obj_probe$arch"
   mkdir -p "$obj" "$OUT/tests"
   echo "[probe$arch] compile"
   "$ZIG" c++ -target "$target" "${extra[@]}" "${FLAGS[@]}" \
      -c "$ROOT/src/engine_tables.cpp" -o "$obj/engine_tables.o"
   "$ZIG" c++ -target "$target" "${extra[@]}" "${FLAGS[@]}" \
      -c "$ROOT/tests/clap_probe.cpp" -o "$obj/clap_probe.o"
   echo "[probe$arch] link clap_probe$arch.exe"
   "$ZIG" c++ -target "$target" "${extra[@]}" -Wl,/subsystem:console \
      -o "$OUT/tests/clap_probe$arch.exe" "$obj/engine_tables.o" "$obj/clap_probe.o" \
      -lkernel32 -luser32
   python3 "$ROOT/scripts/patch_pe.py" "$OUT/tests/clap_probe$arch.exe"
}

build_vst2_probe() {
   local arch="$1" target="$2"; shift 2
   local extra=("$@")
   local obj="$OUT/obj_probe$arch"
   mkdir -p "$obj" "$OUT/tests"
   echo "[vst2-probe$arch] compile"
   "$ZIG" c++ -target "$target" "${extra[@]}" "${FLAGS[@]}" \
      -c "$ROOT/tests/vst2_probe.cpp" -o "$obj/vst2_probe.o"
   echo "[vst2-probe$arch] link vst2_probe$arch.exe"
   "$ZIG" c++ -target "$target" "${extra[@]}" -Wl,/subsystem:console \
      -o "$OUT/tests/vst2_probe$arch.exe" "$obj/engine_tables.o" "$obj/vst2_probe.o" \
      -lkernel32 -luser32
   python3 "$ROOT/scripts/patch_pe.py" "$OUT/tests/vst2_probe$arch.exe"
}

build_vst3_probe() {
   local arch="$1" target="$2"; shift 2
   local extra=("$@")
   local obj="$OUT/obj_probe_vst3$arch"
   mkdir -p "$obj" "$OUT/tests"
   echo "[vst3-probe$arch] compile"
   local probe_sources=(
      "src/engine_tables.cpp|$obj/engine_tables.o"
      "tests/vst3_probe.cpp|$obj/vst3_probe.o"
      "third_party/vst3sdk/public.sdk/source/vst/vstinitiids.cpp|$obj/vstinitiids.o"
      "third_party/vst3sdk/pluginterfaces/base/coreiids.cpp|$obj/coreiids.o"
      "third_party/vst3sdk/public.sdk/source/common/commoniids.cpp|$obj/commoniids.o"
      "third_party/vst3sdk/pluginterfaces/base/funknown.cpp|$obj/funknown.o"
   )
   for item in "${probe_sources[@]}"; do
      local src="${item%%|*}"
      local dst="${item##*|}"
      "$ZIG" c++ -target "$target" "${extra[@]}" "${VST3_FLAGS[@]}" \
         -c "$ROOT/$src" -o "$dst"
   done
   echo "[vst3-probe$arch] link vst3_probe$arch.exe"
   "$ZIG" c++ -target "$target" "${extra[@]}" -Wl,/subsystem:console \
      -o "$OUT/tests/vst3_probe$arch.exe" "$obj"/*.o \
      -lkernel32 -luser32 -lole32
   python3 "$ROOT/scripts/patch_pe.py" "$OUT/tests/vst3_probe$arch.exe"
}

# Target Windows 7 (_WIN32_WINNT=0x0601) so Zig's bundled libc++ uses the
# GetProcAddress fallback instead of importing GetSystemTimePreciseAsFileTime,
# which only exists on Windows 8+.
WIN7_X64=x86_64-windows.win7-gnu
WIN7_X86=x86-windows.win7-gnu
build_plugin 64 "$WIN7_X64"
build_plugin 32 "$WIN7_X86" -mcpu=pentium4
build_vst2 64 "$WIN7_X64"
build_vst2 32 "$WIN7_X86" -mcpu=pentium4
build_vst3 64 "$WIN7_X64"
build_vst3 32 "$WIN7_X86"
build_probe 64 "$WIN7_X64"
build_probe 32 "$WIN7_X86" -mcpu=pentium4
build_vst2_probe 64 "$WIN7_X64"
build_vst2_probe 32 "$WIN7_X86" -mcpu=pentium4
build_vst3_probe 64 "$WIN7_X64"
build_vst3_probe 32 "$WIN7_X86" -mcpu=pentium4

echo "build complete:"
echo "  $OUT/win64/SRSWOW-Wrapper.clap"
echo "  $OUT/win32/SRSWOW-Wrapper.clap"
echo "  $OUT/win64/SRSWOW-Wrapper.vst3"
echo "  $OUT/win32/SRSWOW-Wrapper.vst3"
echo "  $OUT/win64/SRSWOW-Wrapper.dll"
echo "  $OUT/win32/SRSWOW-Wrapper.dll"
echo "  $OUT/tests/clap_probe64.exe"
echo "  $OUT/tests/clap_probe32.exe"
echo "  $OUT/tests/vst2_probe64.exe"
echo "  $OUT/tests/vst2_probe32.exe"
echo "  $OUT/tests/vst3_probe64.exe"
echo "  $OUT/tests/vst3_probe32.exe"
