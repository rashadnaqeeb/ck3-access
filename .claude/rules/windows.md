---
paths:
  - "src/win/**"
  - "src/loader/**"
  - "tools/win/**"
  - "tools/win_*.py"
  - "docs/windows-todo.md"
  - "docs/platforms.md"
---

# Windows

## Mac first (the user, 2026-11-19)

Keeping Windows level with every Mac change costs a Windows search for every new place in the program file and a
VM run of five minutes or more per launch, so work is Mac-only:

- **A Mac addition never breaks Windows; it only leaves Windows without it.** A binding row Windows lacks stays
  `kUnknown`, and the code reading it answers "cannot tell" and does without (`game::frontend::saves_listed`: the
  main menu reads Continue as it shows). Never a guessed number, never a wrong reading. Each gap is a line in
  `docs/windows-todo.md`, written when the gap is made.
- **Big questions are answered early, mostly without the VM.** Before building on a new kind of access to the game
  (calling a function, a new subsystem, a new calling shape), check that Windows has it at all: MSVC inlines
  small functions, lays some classes out differently and passes member results the other way round (below). The
  Windows exe is on the Mac (`build/windows/ck3.exe`) and the `binary-research` skill's Windows tools read it
  there. The VM only when the question needs the game running, and only when the user has asked for it.
- **Windows is brought level only when the user calls for it** (a release will need it: that is where the
  players are). Not as a side task, and not "while we are at it".
- A game patch: the Mac is carried across; the Windows rows stay on their build until a catch-up (`game-patch`
  skill). An unknown build turns the mod off on Windows with its one line, which is the honest state.
- What stays on the Mac and costs nothing: `tools/check.sh` runs `tools/win_rows.py` against the kept exe; keep it
  passing.

The full story is `docs/platforms.md`; what is still open is `docs/windows-todo.md` (read it before Windows work).
The VM is touched only through the `parallels` skill and only when the user has asked for it in this conversation.
Driving the Windows game is the `dev-loop` skill's "The game in the VM"; a game patch is the `game-patch` skill.

## What runs

- The loader (`src/win/loader.cpp`), the core and the whole binding (`src/win/game_binding.cpp`, the rows of ONE
  build, the current one) build with clang-cl in the VM and run in the game there, level with the Mac since
  2026-12-08, and hand their lines to NVDA.
- **Getting in: the loader beside `ck3.exe` as a stand-in `winmm.dll`** (`tools/win/build.ps1 -Proxy`;
  `src/win/proxy_exports.h`), LIVE 2026-11-19. Not `version.dll`: Windows' own compatibility database names
  `ck3.exe`, and the layer it applies (AcGenral.dll) loads System32's version.dll before the game's imports are
  resolved (found by listing the process's library loads in order, with the debug API; `tools/win/loads.ps1`). A
  dev run uses `ck3access_launch.exe` and leaves the game's folder alone.

- The launcher (`src/launcher/win/main.cpp`, `CK3Access.exe`) builds with the rest and is tested by
  `uv run tools/launcher_selftest.py --win` (`.claude/rules/launcher.md`). The unit tests build in the VM too:
  `vmrun cmd /c 'cmake --build %LOCALAPPDATA%\CK3Access\build --target ck3core_tests'`, then run
  `ck3core_tests.exe` from that folder (all passed 2026-11-19).

## Build and check

- `vmps tools/win/build.ps1` (clang-cl for x64, CMake and Ninja inside the VM). It does not build the unit tests
  (the `vmrun` command above does). **After a build that FAILED nothing may be launched**: read the build's last
  line first (a game was once started on the old loader because the two commands were chained).
- `vmps tools/win/selftest.ps1` is the Mac self-test's twin (25 checks, a minute, no game, no speech): run it after
  a change to `src/win/loader.cpp` or `src/loader/shared.cpp`.
- `uv run tools/win_rows.py` checks every row of the Windows binding against `build/windows/ck3.exe` on the Mac,
  with no VM (`tools/check.sh` runs it when that exe is there).

## The binding on Windows

- Every row of the Windows file says where its number was read from as `@0xADDRESS` of a function: keep that up,
  it is what `win_rows.py` checks an offset against and carries a global over by.
- Windows has RTTI class names only, and CLASSES need no table there: an object's class is read from its vtable's
  type information by name (`loader::vtable_name`, `binding::is_a`). Functions and members are rows, each found
  with the Mac as the guide and each saying how (the `binary-research` skill, "Windows").
- **Some of the Mac's functions do not exist on Windows**: MSVC inlined them (`SetFocus`, `LocalizeStringView`,
  `LocalizeGetCurrentLanguage`, `CallTagTooltipCallbacks`, the application and game-rules getters). The Windows
  binding then does what their callers do, from the same members, in a function of its own. Expect this for any
  small function.
- `tools/win_match.py` is where a search for a new row starts: the Mac's names carried over in bulk (evidence, not
  proof: read the function). A class of 8 bytes (CFixedPoint, CVector<float, 2>, CPixel) comes back from a member
  through a pointer in rdx, never in rax. A string the game returns is never a `std::string` of the mod's: take it in
  raw room, copy it, give it to the game's destructor (`rows::free_string`, `rows::returned_string`).
- Two more differences that are code and not numbers: an event class can be laid out differently
  (`binding::make_tooltip_event`), and a MEMBER function returning a class takes `this` in rcx and the result's
  room in rdx, the reverse of what a pointer to a free function would pass: call it through a wrapper, and give a
  string it returns back to the game's own string destructor.
- The Windows `ck3.exe` of the CURRENT build is at `build/windows/` (copied from the VM, read-only), with the names
  found in it (`names.tsv`); earlier builds, each with its exe, its names and the notes of how things were found
  in it, are `build/windows-<steam build>/`. Never delete one of these folders: the notes exist nowhere else.
- Anything done on the Mac that Windows still needs goes in `docs/windows-todo.md`.

## Traps

- **The exit crash, and its cure through the GAME'S OWN `atexit`** (LIVE 2026-11-19). With a tag tooltip made,
  Exit to Desktop ended in a heap-corruption crash (0xc0000374, no window, no crash reporter: only Windows' event
  log knows); with none, exit code 0. It is the Mac's exit hang (`.claude/rules/loader.md`). ck3.exe carries its
  own C library, so its exit list is not the loader's: the binding finds the game's `atexit` and the loader
  registers the zeroing there (`Services::zero_at_exit`'s third argument).
- **"The process is gone" is not "it exited cleanly"**: hold the process (`$p.Handle`) before it ends, read its
  exit code, and ask the Application event log (`tools/win/ended.ps1`; `ck3.py --win quit` uses it). A first test
  that only watched the process list called the crash above a clean exit.
- Windows hands a CONSOLE program its starter's output pipe even when told to inherit nothing: a script that
  captures the launcher's output then waits for as long as the program it started lives. The self-test's stand-in
  is a windowed program for that reason (the game is one).
- A user folder shared between two installs of the game shares `pdx_settings.txt`: the Mac writes renderer
  "Vulkan" and the Windows game then crashes at start in a VM with no Vulkan. Not the mod; `-dx11` overrides. Dev runs
  no longer share it: the Windows game takes `-userdir` on the VM's disk (`tools/win/run.ps1`), and runs beside the
  Mac's only with the VM offline (`ck3.py --win offline`; the `dev-loop` skill, "The game in the VM").
- The Windows prototype of June 2026 (proxy `version.dll`, `Present` hook, RTTI resolver) is
  `src/win/proxy_prototype.cpp`, with `docs/re_windows_prototype.md`. Its numbers (+0x390 text, the vtable RVAs)
  are for an older build. Do not use them.
