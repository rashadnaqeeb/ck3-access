#!/usr/bin/env bash
# Build the research loader and every probe into the install folder (outside ~/Documents: the game may not load
# code from there). Usage: spikes/mac/build.sh [probe name ...]   (no names: the loader and all probes)
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEST="${CK3ACCESS_DIR:-$HOME/Library/Application Support/CK3Access/dev}"
FW="$(cd "$HERE/../.." && uv run tools/gamepath.py | sed -n 's/^game dir: //p')/binaries/ck3.app/Contents/Frameworks"
mkdir -p "$DEST/probes" "$DEST/prism-plugins"
# Speech (the speak probe): libprism.dylib beside the loader, from PRISM_DYLIB when set. A screen reader that ships
# its own Prism plugin: put or link that plugin in prism-plugins/ (machine-local, never in the repo).
if [ -n "${PRISM_DYLIB:-}" ]; then cp -f "$PRISM_DYLIB" "$DEST/libprism.dylib"; fi
CXX=(clang++ -std=c++17 -arch arm64 -mmacosx-version-min=13.4 -O1 -g -dynamiclib -Wall -Wno-unused-function -I "$HERE")
if [ $# -eq 0 ]; then
  if pgrep -qx ck3; then
    echo "loader: game is running, not rebuilt (a loaded library cannot be replaced)"
  else
    "${CXX[@]}" "$HERE/loader.cpp" -o "$DEST/libck3access_dev.dylib" -L "$FW" -lfmodstudio -lfmod -Wl,-rpath,"$FW" -framework AppKit -lobjc
    echo "built $DEST/libck3access_dev.dylib"
  fi
  set -- $(cd "$HERE/probes" 2>/dev/null && ls *.cpp 2>/dev/null | sed 's/\.cpp$//')
fi
for p in "$@"; do
  "${CXX[@]}" "$HERE/probes/$p.cpp" -o "$DEST/probes/$p.dylib"
  echo "built probe $p"
done
