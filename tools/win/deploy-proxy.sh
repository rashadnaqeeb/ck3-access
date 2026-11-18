#!/usr/bin/env bash
# Deploy (or revert) the proxy into the CK3 binaries dir.
#   deploy-proxy.sh           install: version_orig.dll + our version.dll
#   deploy-proxy.sh -u        revert: remove both
# The binaries dir is under Program Files, so this likely needs an elevated shell.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
GAME_BIN="/c/Program Files (x86)/Steam/steamapps/common/Crusader Kings III/binaries"
SYS_VERSION="/c/Windows/System32/version.dll"

if [ ! -d "$GAME_BIN" ]; then
  echo "ERROR: game binaries dir not found: $GAME_BIN" >&2
  exit 1
fi

if [ "${1:-}" = "-u" ]; then
  rm -f "$GAME_BIN/version.dll" "$GAME_BIN/version_orig.dll"
  echo "reverted: removed version.dll and version_orig.dll from binaries"
  exit 0
fi

# Ship the real system version.dll as version_orig.dll (our forwarder target).
cp -f "$SYS_VERSION" "$GAME_BIN/version_orig.dll"
# Ship our proxy.
cp -f "$ROOT/build/win/version.dll" "$GAME_BIN/version.dll"

echo "deployed:"
echo "  $GAME_BIN/version.dll      (proxy)"
echo "  $GAME_BIN/version_orig.dll (real version.dll)"
