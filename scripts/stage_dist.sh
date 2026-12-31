#!/usr/bin/env bash
# Assemble the release layout and zip packages from the build outputs.
# SRS engine DLLs are intentionally NOT copied or packaged; users supply
# their own licensed SRS engine DLLs under engines/ next to the plugin.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="${BUILD:-$ROOT/build}"
DIST="${DIST:-$ROOT/dist}"

need() {
   if [ ! -f "$1" ]; then
      echo "error: required file missing: $1" >&2
      exit 1
   fi
}

need "$BUILD/win64/SRSWOW-Wrapper.clap"
need "$BUILD/win32/SRSWOW-Wrapper.clap"
need "$BUILD/win64/SRSWOW-Wrapper.vst3"
need "$BUILD/win32/SRSWOW-Wrapper.vst3"
need "$BUILD/win64/SRSWOW-Wrapper.dll"
need "$BUILD/win32/SRSWOW-Wrapper.dll"
need "$ROOT/README.md"
need "$ROOT/PARAMETERS.md"

rm -rf "$DIST/win32" "$DIST/win64"
rm -f "$DIST"/*.zip
mkdir -p "$DIST/win32" "$DIST/win64"

cp "$BUILD/win32/SRSWOW-Wrapper.clap" "$DIST/win32/SRSWOW-Wrapper.clap"
cp "$BUILD/win64/SRSWOW-Wrapper.clap" "$DIST/win64/SRSWOW-Wrapper.clap"
cp "$BUILD/win32/SRSWOW-Wrapper.vst3" "$DIST/win32/SRSWOW-Wrapper.vst3"
cp "$BUILD/win64/SRSWOW-Wrapper.vst3" "$DIST/win64/SRSWOW-Wrapper.vst3"
cp "$BUILD/win32/SRSWOW-Wrapper.dll" "$DIST/win32/SRSWOW-Wrapper.dll"
cp "$BUILD/win64/SRSWOW-Wrapper.dll" "$DIST/win64/SRSWOW-Wrapper.dll"

python3 - "$ROOT" "$BUILD" "$DIST" <<'PY'
import os
import sys
import zipfile

root, build, dist = sys.argv[1:4]
for arch in ("win32", "win64"):
    zpath = os.path.join(dist, f"SRSWOW-Wrapper-{arch}.zip")
    entries = []
    for ext in ("clap", "dll", "vst3"):
        entries.append((os.path.join(build, arch, f"SRSWOW-Wrapper.{ext}"),
                        f"SRSWOW-Wrapper.{ext}"))
    for extra in ("README.md", "PARAMETERS.md", "third_party/clap/include/clap/clap.h"):
        entries.append((os.path.join(root, extra), extra))
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as zf:
        for full, arcname in entries:
            zf.write(full, arcname)
    print(f"  {os.path.basename(zpath)}")
PY

echo "staged release (SRS engine DLLs are not included):"
find "$DIST" -type f -printf '  %P\n' | sort
