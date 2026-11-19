#!/usr/bin/env bash
# Build everything the game loads, and the launcher app, and put them in the install folder (outside ~/Documents: the
# game may not load code from there). Usage: tools/mac/build.sh [probe name ...]
#   no names: the core library (always), the locale files, the loader (only while the game is NOT running: a loaded
#             library cannot be replaced) and every probe.
#   names:    only those probes.
# After a build with the game running, `uv run tools/ck3.py reload` puts the new core into the game.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
DEST="${CK3ACCESS_DIR:-$HOME/Library/Application Support/CK3Access/dev}"
mkdir -p "$DEST/probes" "$DEST/prism-plugins"
# Speech: libprism.dylib beside the loader, from PRISM_DYLIB when set. A screen reader that ships its own Prism plugin:
# put or link that plugin in prism-plugins/ (machine-local, never in the repo).
if [ -n "${PRISM_DYLIB:-}" ]; then cp -f "$PRISM_DYLIB" "$DEST/libprism.dylib"; fi
CXX=(clang++ -std=c++20 -arch arm64 -mmacosx-version-min=13.4 -O1 -g -dynamiclib -Wall -Wno-unused-function -I "$ROOT/src" -I "$ROOT/probes")
if [ $# -eq 0 ]; then
  [ -f "$ROOT/build/mac/build.ninja" ] || cmake -S "$ROOT" -B "$ROOT/build/mac" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo > /dev/null
  cmake --build "$ROOT/build/mac" --target ck3access_core | tail -1
  # Copied to a temporary name and renamed, so the game never sees half a file.
  cp -f "$ROOT/build/mac/libck3access_core.dylib" "$DEST/libck3access_core.dylib.new"
  mv -f "$DEST/libck3access_core.dylib.new" "$DEST/libck3access_core.dylib"
  rm -rf "$DEST/locale.new" && cp -R "$ROOT/locale" "$DEST/locale.new" && rm -rf "$DEST/locale" && mv "$DEST/locale.new" "$DEST/locale"
  echo "built $DEST/libck3access_core.dylib and locale/"
  # The launcher app, beside the loader it starts the game with (it looks for the loader in the folder it is in).
  cmake --build "$ROOT/build/mac" --target ck3access_launcher | tail -1
  APP="$DEST/CK3 Access.app"
  rm -rf "$APP.new" && cp -R "$ROOT/build/mac/CK3 Access.app" "$APP.new"
  mkdir -p "$APP.new/Contents/Resources" && cp -R "$ROOT/locale" "$APP.new/Contents/Resources/locale"
  codesign --force --sign - "$APP.new" > /dev/null 2>&1
  rm -rf "$APP" && mv "$APP.new" "$APP"
  echo "built $APP"
  if pgrep -qx ck3; then
    echo "loader: game is running, not rebuilt (a loaded library cannot be replaced)"
  else
    FW="$(cd "$ROOT" && uv run tools/gamepath.py | sed -n 's/^game dir: //p')/binaries/ck3.app/Contents/Frameworks"
    "${CXX[@]}" "$ROOT/src/mac/loader.cpp" "$ROOT/src/loader/shared.cpp" -o "$DEST/libck3access_loader.dylib" -L "$FW" -lfmodstudio -lfmod -Wl,-rpath,"$FW" -framework AppKit -lobjc
    echo "built $DEST/libck3access_loader.dylib"
  fi
  set -- $(cd "$ROOT/probes" 2>/dev/null && ls *.cpp 2>/dev/null | sed 's/\.cpp$//')
fi
for p in "$@"; do
  "${CXX[@]}" "$ROOT/probes/$p.cpp" -o "$DEST/probes/$p.dylib"
  echo "built probe $p"
done
