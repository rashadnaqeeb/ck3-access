#!/usr/bin/env bash
# Start the game directly (no launcher) with the research loader injected, detached from this shell.
# Dev-run settings: muted (CK3ACCESS_MUTE), the app's self-activation refused (CK3ACCESS_NOFOCUS) and no fullscreen
# Space, so the launch does not pull keyboard focus away from whoever is using the Mac. Extra arguments go to the game.
# Output: <install folder>/game.out and loader.log. Stop the game with: pkill -x ck3
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEST="${CK3ACCESS_DIR:-$HOME/Library/Application Support/CK3Access/dev}"
GAME="$(cd "$HERE/../.." && uv run tools/gamepath.py | sed -n 's/^game dir: //p')"
if pgrep -qx ck3; then echo "the game is already running"; exit 1; fi
cd "$GAME/binaries/ck3.app/Contents/MacOS"
# No nohup or env in front: they are system binaries, and dyld strips DYLD_* variables from those, so the variable
# would never reach the game. The shell passes it straight to the game's own exec.
DYLD_INSERT_LIBRARIES="$DEST/libck3access_dev.dylib" CK3ACCESS_MUTE=1 CK3ACCESS_NOFOCUS=1 \
  SDL_VIDEO_MAC_FULLSCREEN_SPACES=0 ./ck3 -gdpr-compliant "$@" > "$DEST/game.out" 2>&1 < /dev/null &
disown
echo "started pid $!"
