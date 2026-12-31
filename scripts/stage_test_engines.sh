#!/usr/bin/env bash
# Local testing helper only: copy SRS engine DLLs from ../RTKSRS into
# dist/win32/engines and dist/win64/engines so the probes/selftests can load
# the engines. These DLLs are NOT part of the release layout or zip packages
# produced by stage_dist.sh.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORKSPACE="${WORKSPACE:-$(cd "$ROOT/.." && pwd)}"
DIST="${DIST:-$ROOT/dist}"
RTK="$WORKSPACE/RTKSRS"

need() {
   if [ ! -f "$1" ]; then
      echo "error: required file missing: $1" >&2
      exit 1
   fi
}

for f in SRSWOW.dll SRSHP360.dll SRSTSHD.dll SRSTSXT.dll; do
   need "$RTK/$f"
done
for f in SRSWOW64.dll SRSHP64.dll SRSTSH64.dll SRSTSX64.dll; do
   need "$RTK/$f"
done

mkdir -p "$DIST/win32/engines" "$DIST/win64/engines"
for f in SRSWOW.dll SRSHP360.dll SRSTSHD.dll SRSTSXT.dll; do
   cp "$RTK/$f" "$DIST/win32/engines/$f"
done
for f in SRSWOW64.dll SRSHP64.dll SRSTSH64.dll SRSTSX64.dll; do
   cp "$RTK/$f" "$DIST/win64/engines/$f"
done

echo "copied SRS engine DLLs into dist/win*/engines for local testing only"
