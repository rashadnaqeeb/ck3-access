#!/usr/bin/env bash
# Runs the real loader and the real core WITHOUT the game: they are injected into a tiny stand-in program named
# `ck3` that does nothing but run the main queue. Checks the symbol index, the tick, the core's start, the language
# follow, a reload, the speech history and the fault guard. Nothing is spoken: the scratch install folder has no
# Prism library, so the core reports "no speech" and only records what it would have said.
# Refuses to run while the real game is up (same process name, same port).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
if pgrep -qx ck3; then echo "a process named ck3 is running; not starting the self-test"; exit 1; fi
WORK="$(mktemp -d "${TMPDIR:-/tmp}/ck3access-selftest.XXXXXX")"
trap 'pkill -9 -f "$WORK/ck3" 2>/dev/null || true; rm -rf "$WORK"' EXIT
CK3ACCESS_DIR="$WORK/install" "$HERE/build.sh" > "$WORK/build.log" 2>&1 || { cat "$WORK/build.log"; exit 1; }
cat > "$WORK/stand_in.cpp" <<'CPP'
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <csignal>
#include <cstdlib>
// What the core asks the game for, under the game's own symbol name.
extern "C" __attribute__((used)) const char* LocalizeGetCurrentLanguage() { return "l_german"; }
int main() {
  // SIGTERM = "the player quit": leave through exit(), as the game does, with the core still loaded and running.
  signal(SIGTERM, SIG_IGN);
  dispatch_source_t quit = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0, dispatch_get_main_queue());
  dispatch_source_set_event_handler_f(quit, [](void*) { exit(0); });
  dispatch_resume(quit);
  CFRunLoopRun();
}
CPP
clang++ -arch arm64 -O0 "$WORK/stand_in.cpp" -o "$WORK/ck3" -framework CoreFoundation
# The stand-in is not a build of the game the core knows, and an unknown build turns the mod off: run it anyway.
CK3ACCESS_DEV=1 CK3ACCESS_ANY_BUILD=1 DYLD_INSERT_LIBRARIES="$WORK/install/libck3access_loader.dylib" "$WORK/ck3" > "$WORK/out.txt" 2>&1 &
HOST=$!
get() { curl -s --max-time 30 -H 'X-CK3Access: dev' "http://127.0.0.1:8772$1"; }
for _ in $(seq 1 50); do get /health 2>/dev/null | grep -q "indexed 1" && break; sleep 0.2; done
fail=0
check() {   # check <label> <text> <expected substring>
  if printf '%s' "$2" | grep -qF -- "$3"; then echo "ok    $1"; else echo "FAIL  $1: wanted '$3', got:"; printf '%s\n' "$2" | sed 's/^/        /'; fail=1; fi
}
sleep 0.5
check "loader indexed the image"          "$(get /health)"                 "indexed 1"
check "a request without the header is refused" "$(curl -s --max-time 30 'http://127.0.0.1:8772/core?cmd=key&arg=enter')" "refused"
check "symbol lookup by name"             "$(get '/sym?name=_LocalizeGetCurrentLanguage')" "0x1"
status="$(get '/core?cmd=status')"
check "core started on the first tick"    "$(get /core)"                   "core running, load 1"
check "core follows the game's language"  "$status"                        "speaking german"
check "no speech library, said so"        "$status"                        "no speech"
check "start line recorded, in German"    "$(get '/core?cmd=spoken')"      "0: CK3 Access geladen"
t1="$(get /health | sed -n 's/^ticks //p')"; sleep 0.5; t2="$(get /health | sed -n 's/^ticks //p')"
if [ "$t2" -gt "$((t1 + 10))" ]; then echo "ok    ticking ($((t2 - t1)) ticks in half a second)"; else echo "FAIL  ticking: $t1 then $t2"; fail=1; fi
check "reload replaces the core"          "$(get /reload)"                 "core running, load 2"
check "the new core starts fresh"         "$(get '/core?cmd=spoken')"      "cursor: 1"
check "a probe runs on the main thread"   "$(get '/probe?name=hello')"     "main thread"
check "a faulting probe is contained"     "$(get '/probe?name=hello&arg=fault')" "FAULTED"
check "the core still answers afterwards" "$(get '/core?cmd=status')"      "ticks"
check "an unknown command is refused"     "$(get '/core?cmd=nonsense')"    "unknown command"
# A core that fails in its tick must be turned off AND stopped (or its key filter would outlive it), and the loader
# then starts it afresh a second later, with a line that says so. The third failure in a row is the last: the
# loader gives up, one more core says that the mod has stopped, and only a reload starts it again.
get '/core?cmd=fail&arg=throw' > /dev/null; sleep 0.3
check "a throwing tick turns the core off" "$(get /core)"                  "THREW: failing on request; restarting"
check "and the failed core was stopped"   "$(cat "$WORK/install/loader.log")" "core: stopped"
sleep 1.5
check "the loader restarted it"           "$(get /core)"                   "core running, load 3 (restarted after: tick THREW"
check "and the new core says so"          "$(get '/core?cmd=spoken')"      "0: CK3 Access ist auf ein Problem"
get '/core?cmd=fail&arg=fault' > /dev/null; sleep 0.3
check "a faulting tick turns the core off" "$(get /core)"                  "FAULTED"
sleep 1.5
check "restarted after a fault"           "$(get /core)"                   "core running, load 4"
get '/core?cmd=fail&arg=throw' > /dev/null; sleep 1.8
check "the third failure: the loader gives up" "$(get '/core?cmd=status')" "THE LOADER GAVE UP"
check "and the last core says so"         "$(get '/core?cmd=spoken')"      "0: CK3 Access wurde nach wiederholten Problemen"
check "a reload starts it again"          "$(get /reload)"                 "core running, load 6"
check "as a working core"                 "$(get '/core?cmd=spoken')"      "0: CK3 Access geladen"
check "the host is still alive"           "$(get /health)"                 "indexed 1"
# Quitting with the core loaded and its speech thread running must be a clean exit: static destructors run then, and
# one that terminates (a running std::thread's) makes the game "crash" on every quit.
kill -TERM "$HOST"; rc=0; wait "$HOST" 2>/dev/null || rc=$?
if [ "$rc" -eq 0 ]; then echo "ok    a normal quit with the core loaded exits cleanly"; else echo "FAIL  quit: exit status $rc"; fail=1; fi
# A player's game: no CK3ACCESS_DEV, so nothing listens, and the core is loaded and ticked all the same.
: > "$WORK/install/loader.log"
CK3ACCESS_ANY_BUILD=1 DYLD_INSERT_LIBRARIES="$WORK/install/libck3access_loader.dylib" "$WORK/ck3" > "$WORK/out2.txt" 2>&1 &
HOST=$!
for _ in $(seq 1 50); do grep -q "core: running" "$WORK/install/loader.log" 2>/dev/null && break; sleep 0.2; done
log="$(cat "$WORK/install/loader.log")"
check "without CK3ACCESS_DEV the core still runs" "$log"                   "core: running, load 1"
check "and the dev server is off"         "$log"                           "server: off"
if curl -s --max-time 3 -H 'X-CK3Access: dev' 'http://127.0.0.1:8772/health' > /dev/null; then echo "FAIL  something answers on the dev port"; fail=1; else echo "ok    nothing listens on the dev port"; fi
kill -TERM "$HOST"; wait "$HOST" 2>/dev/null || true
if [ "$fail" -ne 0 ]; then echo "--- loader.log"; cat "$WORK/install/loader.log" 2>/dev/null; echo "--- output"; cat "$WORK/out.txt"; fi
exit $fail
