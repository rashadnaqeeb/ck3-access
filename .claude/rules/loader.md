---
paths:
  - "src/host.h"
  - "src/mac/loader.cpp"
  - "src/mac/speech.cpp"
  - "src/win/loader.cpp"
  - "src/loader/**"
  - "src/app/core.cpp"
  - "src/app/speech.h"
  - "tools/mac/**"
---

# The loader, the core's lifetime, speech

`src/host.h` is what the loader gives the core and the probes; `src/mac/loader.cpp` (and `src/win/loader.cpp`,
with `src/loader/shared.cpp`) is the loader; `src/app/core.cpp` holds the core's four entry points.

## Hot reload

- The loader (`libck3access_loader.dylib`) is injected once and stays; the core (`libck3access_core.dylib`,
  everything the mod does) is replaced by `ck3.py reload` in about a second while the game stays where it is. Only
  a change to the loader itself, or to `src/host.h`, needs a relaunch.
- The core must undo everything it installed in the game in `ck3a_stop` (threads ended and joined, filters
  removed), and never from a static destructor.
- A fault or an exception in the core's tick: the loader calls its `ck3a_stop` at once (so its key filter does not
  outlive it), loads it afresh a second later, and the new core says "ran into a problem and restarted" and reads
  the screen again; the third failure inside two minutes is the last, with one spoken line ("has stopped ...
  restart the game"), until a `reload`. The game lives on throughout. A screen whose `build` throws only loses
  that screen for that render (the navigator logs it once).
- After any change to `src/mac/loader.cpp`, `src/host.h` or the core's entry points: `tools/mac/selftest.sh`
  (about 20 seconds, no game, no speech; it refuses to run while the game is up, and once failed unnoticed for a
  day because of that). It injects the real loader and core into a stand-in program: start, tick, reload, a failing
  core restarted, the loader giving up, the dev server refusing a request without its header and staying off in a
  player's run, a clean exit.

## Lifetime traps

- A core that stops being ticked must be STOPPED, and one that could not be stopped must never be unloaded: its key
  filter would be a call into freed memory, and unloading runs its static destructors while its threads still run
  (the loader stops a failed core itself; the self-test fails a core on purpose to check it).
- **No static object in the core may have a destructor that matters.** Static destructors run when the game exits
  and when the library is unloaded, with the core possibly still running. A `std::thread` that is still running
  when destroyed terminates the process: the game aborted on every quit, and once on a reload, until the speech
  thread became a heap pointer. Teardown belongs in `ck3a_stop`, and anything `ck3a_stop` may not get to run for
  must be safe to abandon.
- **The game hangs on exit once a linked word's tooltip exists, and the mod prevents it** (LIVE 2026-11-18). The
  game keeps tag tooltip widgets in a global (`(anonymous namespace)::TooltipHelper`,
  source/interface/tag_tooltip_callbacks.cpp); its shutdown destroys them with the interface, and at process exit
  the global's destructor destroys them again, faults, and the game's own crash handler never returns: no window,
  a live process, Steam still showing the game as running. The widget is alive all through play
  (`probes/helper.cpp`), so this is the game's doing whoever made the tooltip; the mod makes one whenever a link is
  followed. The core has the loader clear the global's data pointer at exit, after shutdown and before the
  destructors (`Services::zero_at_exit`, registered with `atexit` in mid-run so it runs first; `src/game/gui.cpp`).
  On Windows the same bug is a crash (`.claude/rules/windows.md`).
- A crashed game can look alive: CK3 has its own crash reporter process, and the mod must not load into it.

## Speech

- **A muted core never touches the screen reader** (the user, 2026-11-18: the speech cancel "keeps interrupting my
  other work"). Prism is loaded and the reader reached only when a line is really said aloud, and a stop is sent
  only while a line of the mod's own may still be being said (`src/mac/speech.cpp`). `core status` says "the
  screen reader is not connected" in a muted run: that is the proof. Keep it so: nothing at start-up, on stop or on
  mute may call into Prism.
- Load and call Prism from one speech thread.
- Speech traffic may matter to the screen reader: it logged a crash of its own (a stack overflow in its callback
  code) at 11:56 on 2026-11-18, during unmuted reloads and rapid interrupting lines. Cause not established.

## The dev server

- It exists ONLY in a game started with `CK3ACCESS_DEV=1` (which `run.sh` sets), on loopback port 8772, and
  answers only a request carrying the header `X-CK3Access: dev` (it can press keys in the game, and a web page can
  make a browser send a plain request to a loopback port). A player's game listens to nothing.

## Mac launch traps

- With `DYLD_INSERT_LIBRARIES` the game is NOT dyld image 0 (the inserted library is): find the image whose type is
  `MH_EXECUTE`.
- An `__attribute__((constructor))` ran before the same file's C++ globals were initialized, which then wiped what
  it stored: start from a static object defined last in the file.
- `nohup` and `env` are system binaries and dyld strips `DYLD_*` variables from them: put the variable directly on
  the game's command. The process is named `ck3` (`pgrep -x ck3`); its command line is `./ck3`, so matching a path
  finds nothing.
- A plainly launched game activates itself and takes keyboard focus (SDL calls `activateIgnoringOtherApps:` and
  activates the Dock first). `run.sh` refuses those calls in-process; `SDL_MAC_BACKGROUND_APP` alone did not help.
- Nothing the game loads may live under `~/Documents`: macOS privacy protection made dyld abort Hades II's launch.
  This repo is under Documents, so a deploy step must copy to `~/Library/Application Support/`.
- A `NAME=value %command%` Steam launch option fails ("OS Error 260"); Hades 2 Access uses a small launcher app as
  the first word instead.
