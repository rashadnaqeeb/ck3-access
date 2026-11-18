# The dev loop: server, reload, probes

The center of the project's development story. CK3 takes 10+ minutes to load, the
developer is blind, and the driver of most experiments is an LLM in a terminal. So the
whole loop is built around one rule: the game process starts once and stays up, and
everything else - inspection, input, new code - reaches it over a local socket while it
runs. This is the pattern proven by Tangledeep Access and wotr-access (both live in
sibling repos, see References at the bottom); their games ship a .NET runtime so they eval
C# source directly. CK3 is native, so our equivalents are compiled probe DLLs and a
hot-reloadable logic DLL (01-architecture.md).

## The server

A hand-rolled HTTP/1.1 server on a raw loopback TcpListener-style socket (no http.sys, no
URL ACL), one background thread owned by core, bound to 127.0.0.1 only, port 8772
(Tangledeep uses 8770, wotr-access 8771; distinct so all three can run). Plain-text
request and response bodies; drivable with curl from any shell. The server starts as soon
as the DLL loads, so /health answers during the long load, before the first frame.

## Threading discipline (load-bearing)

The HTTP thread never touches engine state. It parses the request, enqueues a job, and
blocks (with a timeout, default 30s) until the frame pump - the Present hook, on the
render/UI thread - executes the job and signals completion. Every job body runs inside a
structured-exception guard: an access violation or other hardware fault in a job is
caught, logged with the faulting address, and returned as an error response; the game
keeps running. This guard is why a bad experiment costs one HTTP error instead of a
10-minute reload. It is a mitigation, not an absolution: a fault inside an engine call we
made can leave engine state inconsistent, so probes that call engine code (as opposed to
reading memory) are labeled as such and understood to be riskier.

If the pump is not ticking yet (still loading, or the game stopped presenting), the job
times out and says so; /health reports the Present counter so the driver can tell
"loading" from "hung". Open question tracked in 03-facts.md: whether CK3 keeps presenting
when unfocused/minimized. If it stops, the pump stalls while backgrounded and we need a
workaround before background driving works.

## Endpoints

Core handles these itself:

- GET /health - liveness plus pump state (Present count, logic module version, game build).
- GET /status - resolved anchors and their self-check results (the patch canary,
  07-patches.md), loaded module list, blackboard keys.
- POST /probe - body: absolute path to a built probe DLL. Core copies it to a versioned
  name (dodging the file lock so the next build can overwrite the original), loads it,
  runs its exported function once on the pump under the guard, returns its text output,
  unloads it.
- POST /reload - rebuild-and-swap the logic DLL: drain the pump, call logic shutdown,
  FreeLibrary, copy the new build to a versioned name, LoadLibrary, call init. Returns
  what the new module reports (version, anchor checks).
- GET /speech?since=N - spoken lines after cursor N from the ring buffer at the speech
  chokepoint, plus the next cursor. How the driver "hears" the mod without audio.

Everything else is forwarded to the logic module's handle-command export, so logic can
grow verbs without touching core. Planned early verbs, in logic:

- GET /tree - dump the current widget tree (class, name, text, rect, parent/child) as
  indented text. The workhorse.
- POST /input - synthesize a click at a rect, a hover, or a key (05-input.md).
- POST /nav - drive the accessible cursor as a player keypress would, for testing
  navigation without focus on the game window.

Later, macro verbs in the Tangledeep /loadsave spirit: blocking "get me into state X"
operations (dismiss startup popups, load a save) that make session setup one call. For the
main-menu milestone these barely matter - the game sits at the menu for days while we
iterate - but they become valuable in-game.

## Probe workflow

1. Write probe source: one .cpp with a single exported function taking the core services
   struct and a text-output sink.
2. Build it: seconds with clang-cl (scripts/build-probe.sh <name>).
3. POST the built path to /probe; read the text that comes back.
4. Iterate; when a finding is solid, record it in 03-facts.md and fold the code into the
   logic DLL or a finding rule (07-patches.md).

Probes default to read-only (guarded memory reads through core primitives). A probe that
calls engine functions says so in its output header, so the risk is visible in the
transcript. Probes needing state across runs use the core blackboard.

## Reload contract for the logic DLL

- Core owns every hook and thread. Logic installs no hooks, spawns no threads, registers
  nothing with the OS. Its only entry points are init / tick / handle-command / shutdown,
  all called on the pump.
- Logic keeps no pointers into core beyond the services struct handed to init, and core
  keeps no pointers into logic beyond the four exports. Unload is: drain, shutdown, free.
- Persistent state that must survive a reload (cursor identity, settings) is written to
  the blackboard in shutdown and re-read in init. Everything else is rebuilt from the
  live widget tree, which we never cache anyway (06-navigation.md).

## Gating

The entire dev subsystem (server, probe loader, reload) is compiled out of release builds
(a build flag; wotr-access does the same with #if DEBUG and it is the right pattern - a
player build cannot be talked into loading arbitrary DLLs, because the code is absent).
Dev builds enable it via environment variable or a marker file next to the probe log;
the marker survives launcher relaunches that do not inherit the shell environment
(a real failure mode wotr-access hit and solved this way).

## Lessons imported from the two C# harnesses

- Job queue with block-and-timeout, pumped once per frame: identical shape here.
- Speech ring buffer with a monotonic cursor: identical.
- Readiness handshake: a "not ready, retry" response beats blocking forever when the game
  is mid-initialization (Tangledeep's /loadsave learned this the hard way).
- Foreground honesty: the game's own focus flag can lie for background-launched processes;
  ask Win32 (GetForegroundWindow) when it matters for input decisions.
- A tiny dev API surface beats mirroring internals: our services struct plays the role
  wotr-access's DevApi plays.

## References

- Tangledeep Access dev harness: C:\Users\rasha\Documents\tangledeep, Tanglebeep/Dev/
  (DevServer.cs, CSharpEvaluator.cs, DevHttpServer.cs, SpeechLog.cs).
- wotr-access dev harness: C:\Users\rasha\Documents\wotr-access, src/Dev/ (adds the
  DEBUG-only compile-out, the marker-file gate, DevApi).
