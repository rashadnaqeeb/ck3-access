#!/usr/bin/env bash
# Everything that can be checked without a person, in one command. Run it before a commit that touches code.
#   tools/check.sh
# 1. the unit tests of the engine-free core                              (always)
# 2. the core library builds with no warning                             (always)
# 3. every spoken string exists in every language                        (always)
# 4. every name the mod asks the game for is in the game's program file  (needs `sym.py dump`)
# 5. every offset still appears in the game function it was read from    (the same)
#    and every row of the Windows binding fits the Windows exe           (needs build/windows/ck3.exe)
# 6. the code's rules a compiler does not check (tools/lint.py: parts found through Parts, no clock in the app
#    outside its list, no string literal spoken)
# 7. the replay: every modelled screen's code against the snapshots of the game taken on this machine (no game)
# 8. with the game NOT running: the loader and core self-test, in a stand-in program
#    with the game running, muted, at the main menu: the regression walk over every modelled screen
# The eighth is one or the other because the self-test cannot run beside the game (same process name, same port).
# Not here: the launcher's self-test (`uv run tools/launcher_selftest.py`), which puts its windows on the screen;
# run it by hand after a change to the launcher (.claude/rules/launcher.md).
# What none of this checks: how anything SOUNDS. Only a person listening does that.
set -uo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
cd "$ROOT"
failed=()
step() {   # step <label> <command...>: runs it, keeps its output for a failure
  local label="$1"; shift
  local out
  if out="$("$@" 2>&1)"; then echo "ok    $label: $(printf '%s\n' "$out" | tail -1)"
  else echo "FAIL  $label"; printf '%s\n' "$out" | tail -25 | sed 's/^/        /'; failed+=("$label"); fi
}
no_warnings() {
  local out
  out="$(touch src/app/core.cpp && cmake --build build/mac --target ck3access_core 2>&1)" || { printf '%s\n' "$out"; return 1; }
  if printf '%s\n' "$out" | grep -q "warning:"; then printf '%s\n' "$out" | grep -A4 "warning:"; return 1; fi
  echo "built, no warning in what was compiled"
}
[ -f build/mac/build.ninja ] || cmake -S . -B build/mac -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo > /dev/null
step "unit tests" bash -c 'cmake --build build/mac --target ck3core_tests > /dev/null && ./build/mac/ck3core_tests | tail -3 | tr "\n" " "'
step "the core builds" no_warnings
step "languages" bash -c 'uv run tools/locale_status.py | tr "\n" ";" | cut -c1-60'
step "the program file is kept" uv run tools/gamepath.py keep
step "names asked of the game" bash -c 'uv run tools/bindings.py src > /dev/null && echo "all found"'
step "layout offsets" uv run tools/layout_check.py
step "the code's rules" uv run tools/lint.py
step "replay of the snapshots" bash -c 'uv run tools/replay.py | tail -1'
if [ -f build/windows/ck3.exe ]; then step "the Windows rows" bash -c 'uv run tools/win_rows.py | tail -1'
else echo "      (the Windows rows were not checked: no build/windows/ck3.exe on this machine)"; fi
if pgrep -qx ck3; then
  step "regression walk" uv run tools/walk.py
  echo "      (the self-test was skipped: the game is running)"
else
  step "loader and core self-test" bash -c 'out="$(tools/mac/selftest.sh 2>&1)"; rc=$?; [ $rc -eq 0 ] || { printf "%s\n" "$out"; exit 1; }; echo "$(printf "%s\n" "$out" | grep -c "^ok") ok, none failed"'
  echo "      (the regression walk was skipped: the game is not running)"
fi
if [ ${#failed[@]} -eq 0 ]; then echo "ALL CHECKS PASSED"; else echo "FAILED: ${failed[*]}"; exit 1; fi
