#!/usr/bin/env bash
# Start the game directly (no launcher) with the loader injected, detached from this shell.
# Usage: tools/mac/run.sh [--play] [game options]
# Both ways turn the loader's dev server on (CK3ACCESS_DEV): this script is a developer's. A player's game is started
# without it and listens to nothing.
# Dev-run settings: muted (CK3ACCESS_MUTE), the app's self-activation refused (CK3ACCESS_NOFOCUS) and no fullscreen
# Space, so the launch does not pull keyboard focus away from whoever is using the Mac. Extra arguments go to the game.
# Both start the game in debug mode (-debug_mode, the user 2026-11-20: development always runs there): the console
# takes every command (`ck3.py probe console`), and -suppress_error_log keeps the error log from popping open.
# Output: <install folder>/game.out and loader.log. Stop the game with: pkill -x ck3
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEST="${CK3ACCESS_DIR:-$HOME/Library/Application Support/CK3Access/dev}"
GAME="$(cd "$HERE/../.." && uv run tools/gamepath.py | sed -n 's/^game dir: //p')"
if pgrep -qx ck3; then echo "the game is already running"; exit 1; fi
cd "$GAME/binaries/ck3.app/Contents/MacOS"
# No nohup or env in front: they are system binaries, and dyld strips DYLD_* variables from those, so the variable
# would never reach the game. The shell passes it straight to the game's own exec.
if [ "${1:-}" = "--play" ]; then
  # For a person to play: the game takes the keyboard as it normally does, has its sound, and the mod speaks.
  shift
  DYLD_INSERT_LIBRARIES="$DEST/libck3access_loader.dylib" CK3ACCESS_DEV=1 ./ck3 -gdpr-compliant -debug_mode -suppress_error_log "$@" > "$DEST/game.out" 2>&1 < /dev/null &
else
  DYLD_INSERT_LIBRARIES="$DEST/libck3access_loader.dylib" CK3ACCESS_DEV=1 CK3ACCESS_MUTE=1 CK3ACCESS_NOFOCUS=1 \
    SDL_VIDEO_MAC_FULLSCREEN_SPACES=0 ./ck3 -gdpr-compliant -debug_mode -suppress_error_log "$@" > "$DEST/game.out" 2>&1 < /dev/null &
fi
disown
echo "started pid $!"
