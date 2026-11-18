#!/usr/bin/env bash
# Build the exploratory proxy version.dll (src/win/proxy_prototype.cpp) with clang-cl (x64), from Git Bash on
# Windows. Output: build/win/version.dll. Run from anywhere; paths are resolved relative to the repo root.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
mkdir -p "$ROOT/build/win"

# clang-cl wants Windows-style paths; cygpath -m yields C:/... (mixed) form that
# both Git Bash and the compiler accept. Use dash-style flags so MSYS leaves them
# alone (slash flags like /LD get mangled into paths).
SRC="$(cygpath -m "$ROOT/src/win/proxy_prototype.cpp")"
OUT="$(cygpath -m "$ROOT/build/win/version.dll")"

clang-cl -O2 -MD -LD -DUNICODE -D_UNICODE "$SRC" -Fe:"$OUT"

echo "built: $OUT"
