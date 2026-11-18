#!/usr/bin/env bash
# Build the proxy version.dll with clang-cl (x64). Output: dist/version.dll
# Run from anywhere; paths are resolved relative to the repo root.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
mkdir -p "$ROOT/dist"

# clang-cl wants Windows-style paths; cygpath -m yields C:/... (mixed) form that
# both Git Bash and the compiler accept. Use dash-style flags so MSYS leaves them
# alone (slash flags like /LD get mangled into paths).
SRC="$(cygpath -m "$ROOT/src/proxy/version_proxy.cpp")"
OUT="$(cygpath -m "$ROOT/dist/version.dll")"

clang-cl -O2 -MD -LD -DUNICODE -D_UNICODE "$SRC" -Fe:"$OUT"

echo "built: $OUT"
