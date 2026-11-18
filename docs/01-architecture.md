# Architecture

## The problem CK3 poses

Civ-V-Access injected speech into the game's Lua state; OniAccess used Harmony to run C#
inside a .NET game; Factorio Access wrote to the game's stdout and an external launcher
spoke it; Tangledeep Access and wotr-access run C# inside Unity games. All had a clean
in-process seam handed to them.

CK3 has none. It is the Clausewitz/Jomini engine: native C++, symbol-stripped, no Lua, no
managed runtime. Its three modding surfaces (script, the .gui language, data_binding) are
declarative and one-directional: they render game data to the screen and stop. A mod built
on them cannot ask the engine "what is on this screen right now," so it must hand-author an
accessible model of every screen. That per-screen labor is what stalled both prior CK3
attempts (the Agamidae OCR mod and the Crimso777 non-OCR mod).

## Why native injection

Only a native in-process hook can walk the engine's live GUI widget tree, read each
widget's composed text, and invoke widget actions generically, with no per-screen authoring
and automatic coverage of new and DLC screens. The hard requirements (no OCR, no clipboard,
no per-screen mapping, the helper talks to the game directly, full map and UI coverage) are
jointly satisfiable only this way.

The cost is reverse engineering and patch maintenance. CK3 makes this far cheaper than a
typical stripped binary because it ships ~65,810 MSVC RTTI type descriptors with full
source paths, so classes are recoverable by name and we anchor on names, not raw offsets
(07-patches.md).

## Why structured reading, not OCR

Reading the widget tree yields structured data - class, name, text, tree position - as
text. That is the property the whole project turns on. A blind developer working with an
LLM can build, inspect, and maintain text end to end, with no sight at any step. OCR cannot
be maintained that way: when a patch moves the UI, someone has to look at the screen. So
structured reading is not only more robust to patches; it is what makes the mod buildable
and maintainable at all by this team. We still borrow useful parts from the prior OCR work
(09-agami-notes.md).

## The three binaries

The mod is split so that the part that cannot be reloaded is as small as possible and the
part we iterate on reloads in seconds. Rationale and mechanics in 02-dev-loop.md; the
one-line version of why: the game takes 10+ minutes to load, so the design treats a game
restart as the failure mode to engineer away.

### 1. Core (version.dll, permanent, rarely changes)

The injected proxy. Loads at process start, forwards the 17 real version.dll exports to a
shipped version_orig.dll, and provides the stable services everything else runs on:

- The Present hook (IDXGISwapChain::Present, vtable index 8): a per-frame callback on the
  engine's render/UI thread. This is the frame pump, the single place engine state is
  touched.
- The job queue: other threads (the HTTP server) enqueue work; the pump drains it on the
  render thread. Every job runs inside a structured-exception guard, so an access
  violation in experimental code logs and returns an error over HTTP instead of killing
  the game.
- The loopback HTTP dev server (02-dev-loop.md).
- The RTTI resolver (resolve class vtables by mangled name, classify objects by vtable)
  and guarded memory primitives (VirtualQuery-checked reads, the MSVC std::string reader).
- The module loader: loads/unloads the logic DLL and one-shot probe DLLs.
- The speech sink: the Prism call plus the spoken-line ring buffer the dev server reads
  back. (Message composition lives in logic; the final "speak this string" chokepoint and
  its log live in core so they survive reloads.)
- A small string blackboard so probes and logic can persist state across reloads.

Core owns every hook and every thread. Nothing reloadable ever installs a hook or spawns
a thread; that is what makes unloading safe.

### 2. Logic (ckaccess.dll, hot-reloadable, where the mod lives)

Everything that makes the mod a mod: the tree walk (04-widgets.md), identification,
navigation and the handler stack (06-navigation.md), message composition, the input layer
(05-input.md). Exports a tiny C interface (init with a pointer to the core services
struct, per-frame tick, handle-command for dev-server verbs, shutdown). The dev loop is:
edit, rebuild (seconds with clang-cl), POST /reload, test against the live game. The game
never restarts.

### 3. Probes (one-shot DLLs, the eval mechanism)

The native equivalent of the C# /eval endpoint in Tangledeep Access and wotr-access. A
probe is a scrap of C++ with a single exported run function, compiled on the host in a
couple of seconds, loaded via POST /probe, executed once on the frame pump under the
exception guard, its text output returned in the HTTP response, then unloaded. The
"scripting language" is C++ itself with a fast compiler: no interpreter to embed, no
second language, full type access, and code that worked in a probe pastes straight into
the logic DLL. Probes are how offsets get derived, hypotheses get tested, and unknown
engine structures get explored - against the live game, with no reload.

## The language decision (why not C# or an embedded interpreter)

Hosting .NET (CoreCLR via hostfxr) inside ck3.exe is feasible and would give a true C#
REPL like the Unity mods have. Rejected, for one decisive reason and two ordinary ones.
Decisive: crash survival. The most common way to lose the game during memory exploration
is an access violation from a bad pointer. Native SEH (__try/__except) can catch an AV,
log it, and keep the game alive; modern .NET cannot catch AVs at all - the process dies,
and with it 10+ minutes. The C# ergonomics would cost more restarts, not fewer. Ordinary:
the hostfxr bootstrap is real up-front work, and it makes a two-language project where
every core service crosses a marshaling boundary. An embedded interpreter (LuaJIT etc.)
fails the same test differently: a new language boundary and FFI layer, and prototype code
that must then be ported to C++ anyway. Compiled probes give the REPL loop in the language
the mod ships in.

## What stays from the prior mods

The rubric discipline carries over unchanged: one speech chokepoint, a handler-and-context
stack, a message-composition layer, never cache game state (read the live widget at speak
time), no silent failures (every guard that fires logs). The novelty here is only the
seam: we build the bridge to the game ourselves instead of being handed one.

An in-game companion mod (CK3 script/gui) remains an option, not a requirement; the DLL
alone is the whole product. It would only earn its place if a needed value is computed but
never rendered anywhere we can read, in which case a thin, additive gui-plus-localization
mod could publish it as readable text. It is never allowed to override vanilla files.
