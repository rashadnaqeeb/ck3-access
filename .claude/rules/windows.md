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

The full story is `docs/platforms.md`; what is still open is `docs/windows-todo.md` (read it before Windows work).
The VM is touched only through the `parallels` skill and only when the user has asked for it in this conversation.
Driving the Windows game is the `dev-loop` skill's "The game in the VM"; a game patch is the `game-patch` skill.

## What runs

- The loader (`src/win/loader.cpp`), the core and the whole binding (`src/win/game_binding.cpp`, the rows of ONE
  build, the current one) build with clang-cl in the VM and run in the game there: the mod reads and operates the
  main menu and hands its lines to NVDA.
- **Getting in: the loader beside `ck3.exe` as a stand-in `winmm.dll`** (`tools/win/build.ps1 -Proxy`;
  `src/win/proxy_exports.h`), LIVE 2026-11-19. Not `version.dll`: Windows' own compatibility database names
  `ck3.exe`, and the layer it applies (AcGenral.dll) loads System32's version.dll before the game's imports are
  resolved (found by listing the process's library loads in order, with the debug API; `tools/win/loads.ps1`). A
  dev run uses `ck3access_launch.exe` and leaves the game's folder alone.

## Build and check

- `vmps tools/win/build.ps1` (clang-cl for x64, CMake and Ninja inside the VM). The unit tests are not built there
  yet. **After a build that FAILED nothing may be launched**: read the build's last line first (a game was once
  started on the old loader because the two commands were chained).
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
  "Vulkan" and the Windows game then crashes at start in a VM with no Vulkan. Not the mod; `-dx11` overrides.
- The Windows prototype of June 2026 (proxy `version.dll`, `Present` hook, RTTI resolver) is
  `src/win/proxy_prototype.cpp`, with `docs/re_windows_prototype.md`. Its numbers (+0x390 text, the vtable RVAs)
  are for an older build. Do not use them.
