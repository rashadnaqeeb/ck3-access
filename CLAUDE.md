# CK3 Access: a screen-reader accessibility mod for Crusader Kings III

A native mod loaded into the game process that reads the engine's own interface objects and speaks them. Developed
on the Mac, because the Mac build of the game carries the real name of every function; shipped for Windows as well,
because that is where the players are. C++20, CMake and Ninja, clang on the Mac and clang-cl on Windows.

Three sibling mods are the references; the user has both outside authors' permission to reuse their code (keep
their licence notices with anything copied):

- Grimdark (`../gdaccess`, Austin Hicks; for Grim Dawn): how this project is organised and how an agent works on it
  alone. Its `src/core` is the wotr-access UI model in C++ and was the start of ours.
- wotr-access (`../wotr-access`, Bradley Renshaw): the UI standard. Its behaviour is the spec; where Grimdark
  differs, wotr wins.
- Hades 2 Access (`../hades2`, the user's): the closest in mechanics (native, Mac and Windows, loader plus
  reloadable core) and the model for translating the mod's strings.

## Where things are written down

- `docs/status.md`: what works, what is modelled, and what has not been driven yet. Keep it current.
- `docs/game-facts.md`: the game's insides (widgets, .gui files, text, tooltips, focus, input, grids, threads).
  Read it before touching `src/game` or modelling a screen, and add to it. Evidence: `docs/re_mac_binary.md`.
- `docs/platforms.md`: Mac and Windows; `docs/windows-todo.md`: what Windows still needs (read it before Windows
  work; add to it whenever a Mac change creates something Windows needs).
- `docs/devlog.md`: dated history. **Append new dated notes there**, never here.
- `docs/translating.md`, `docs/design-notes.md` (ideas, nothing built), `src/core/README.md` (what changed from
  Grimdark's files), `third_party/README.md`.
- `.claude/rules/`: rules that load with the files they cover (the binding, the loader and speech, screens, the UI
  standard, the core, keys, the launcher, the locale, Windows, the tools).
- `.claude/skills/`: `dev-loop` (driving the running game; load it before any launch, reload or key press),
  `model-screen`, `game-patch`, `binary-research`.
- A new durable rule, fact or trap goes in the narrowest of these that covers it. This file holds only what every
  task needs.

## Build and check

- Once: `cmake -S . -B build/mac -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo`. Then
  `cmake --build build/mac --target check` builds the core and runs its unit tests (a few seconds).
  `tools/mac/build.sh` builds the core, the loader and the probes into the install folder with `locale/`.
- **`tools/check.sh` runs every automatic check; run it before a commit that touches code**: the unit tests, a
  warning-free build of the core, the languages (`tools/locale_status.py`), every name asked of the game
  (`tools/bindings.py`), every offset against its function (`tools/layout_check.py`), the code's rules a compiler
  does not check (`tools/lint.py`), the replay (`tools/replay.py`), the Windows rows (`tools/win_rows.py`, when
  `build/windows/ck3.exe` is there), then the self-test when the game is down or the
  regression walk when it is up. It says which of the last two it skipped.
- `uv run tools/replay.py` (no game, two seconds) is the first regression check for screens: the real `src/app`
  against snapshots of the game's interface taken on this machine (`tests/replay`), each also replayed with the
  keys in `tools/replay_cases.json`. Run it after any change to `src/app`, `src/game` or the core; a deliberate
  change is followed by `replay.py record`, after reading the diff.
- `uv run tools/walk.py` (the game running, muted, at the main menu) checks the game itself: it opens every modelled
  screen, compares the readings, and retakes every screen's snapshot (and checks the replay reads each as the game
  did). Run it after a game patch, a change to how the mod reads the game, and before a release.
- `tools/mac/selftest.sh` (no game, 20 s): after any change to the loader, `src/host.h` or the core's entry points.
- Windows builds and tests in the VM: `.claude/rules/windows.md`.
- **Work is Mac-only** (the user, 2026-11-19): Windows is not kept level change by change. A Mac addition leaves
  Windows without that ability, never wrong, with a line in `docs/windows-todo.md`; the VM is used only for a big
  question about whether something can work on Windows at all, and Windows is brought level only when the user
  calls for it. Details: `.claude/rules/windows.md`.

## The game, the VM and the user's machine

- **Who owns the game.** Claude does not launch, quit, reload into or send input to the game unless the user has
  said so for the current stretch of work (an explicit go-ahead, or an ongoing task the user handed over). The user
  may be at the keyboard, and a launch costs minutes.
- **A dev run is MUTED** and a muted core never touches the screen reader. Turn the voice on only when the user
  asks to listen; `say` is always heard, so only on request. Details: the `dev-loop` skill.
- **Read what is focused before pressing Enter, Left or Right** in the game: blind keys have started a new game and
  moved a slider. Join Game and Host Game's last button put the user's account online: leave them alone.
- **No synthesized input to the real desktop and no focus stealing**: the user is blind and their screen reader
  lives there.
- One game at a time: never start the Mac game while the Windows one runs (they share a Steam account; doing so got
  the Mac's Steam client logged off).
- The "Windows 11" VM is touched only through the `parallels` skill, and only when the user has asked for it in the
  current conversation. Windows paths such as `C:\Users\rashadnaqeeb\Documents` in this repo are `~/Documents`.
- `build/` is not all reproducible: the notes of how each Windows address was found, and the names files, are there
  and nowhere else. Never `rm -rf` a folder in it; move it aside.

## Rules for all code

- Read the game live; never cache its state. Reading is the default; a call into the engine is a deliberate, named
  choice, made on the game's thread.
- **Wait for a thing, not for a time** (the user, 2026-11-19): when the mod waits for the game, it waits for the
  event itself (a part shown, a flag of the game's set, a frame of the game's run), never for a number of seconds
  or ticks that guesses how long the game takes. Details: `.claude/rules/screens.md`.
- Never hold a game pointer or a graph node across frames: hold an identity and re-find it. What a node SAYS is
  read from the game when it is said, never captured when the node is built.
- **Only `src/mac/game_binding.cpp` and `src/win/game_binding.cpp` hold a symbol spelling, an offset, the game's
  string layout or the compiler's dynamic cast**; `src/game/binding.h` declares them. Never derive a Windows number
  from a Mac one. Details: `.claude/rules/binding.md`.
- **Read the whole disassembled function before calling it or taking an offset from it**, and write down beside
  the binding how it is called (`.claude/rules/binding.md`). Guessing has faulted the game.
- Never speak data read through a location that failed its check. An unknown game build means the mod is off, with
  one spoken line saying so.
- Activate things through the game's own handlers, so their sounds and checks run. Hook as lightly as possible:
  call or read, then replace a pointer the engine calls through, then patch code only as a last resort.
- **Every string the mod speaks is localized in all nine of the game's languages**: no English literal in a speech
  path, and a change that adds or changes an English key translates it into the other eight in the same change
  (`.claude/rules/locale.md`). Game text passes through untouched.
- Nothing engine-free goes untested: a change to `src/core/` comes with its test in `tests/`.
- Never ship anything derived from Paradox's files (symbol dumps, RTTI maps, parsed .gui data): generate it on the
  machine that has the game. `build/` is gitignored for that reason.

## Conventions

- **Commit each finished change on main without asking** (the user tests in batches and reports back). An untested
  change is still committed, and both the commit and the report say it is untested. Never push or publish without
  being asked.
- A change is finished when `tools/check.sh` passes and, for anything touching the game, it was driven through the
  dev loop and the spoken result read back. What could not be verified is stated, not implied.
- **The user tests by ear on their own and reports what is wrong** (the user, 2026-11-19). Never report, in a reply,
  a commit or a document, that nobody has listened to something or heard a translation: it is obvious and
  exhausting. "Not verified" means what the mod could not be driven through, nothing else.
- README.md is the player's document: keys and what they do, not internals. Every player-facing KEY goes in it in
  the same change that adds or rebinds it.
- CHANGES.md is the player-facing changelog: each player-visible change gets a `- ` bullet under `# Unreleased` at
  the top (create the heading if the top section is a release), in plain player language, keys in backticks, a fix
  as `Fix: ...`, caveats as sub-bullets, no internals. A release renames the heading to `# <version> (<date>)`.
- Record every live experiment's result, pass or fail, in `docs/devlog.md` with its date, and update
  `docs/status.md` when what works changes.
- A fact goes in with the function or file it was read from and whether it was seen live; "read statically" and
  "verified in the running game" are different claims.
