---
name: game-patch
description: Carrying the mod to a new build of Crusader Kings III after Steam patched it, on the Mac and on Windows - symbol dump, disassembly, binding and offset checks, the Windows rows ported, the walk, the build added as verified. Use when the core reports an unknown game build or the user says the game updated.
---

# A game patch

Background and what each kind of change breaks: `docs/platforms.md`, "Game patches". Done for real on 2026-11-19
(Steam build 26622941 to 26757580; devlog). Steam patches the game the moment it stops running, on either machine,
without a word: the first sign is the core's first log line (and `core status`) naming a build whose UUID is not in
`kVerified`, and the mod is off.

**Keep the previous build's program file**, or there is nothing to compare the new one with. `tools/check.sh`
clones the installed Mac binary to `build/mac-builds/<steam build>/ck3` whenever that build has no copy
(`gamepath.py keep`, a `cp -c` clone that costs no disk until Steam replaces the original). Windows exes are kept as
`build/windows-<steam build>/`. Never delete or `rm -rf` a folder in `build/`: the notes of how each Windows address
was found exist only there.

## The Mac

1. `uv run tools/sym.py dump` (8 s), then `uv run tools/disasm_all.py` (22 s).
2. `uv run tools/bindings.py`: every name the source asks for must still exist.
3. `uv run tools/layout_check.py`: every offset of `src/mac/game_binding.cpp` against its function. It also says
   which of those functions changed shape since the build it last recorded and prints what changed: read each of
   those again whole, and when they have been, delete the older record in `build/layout/`.
4. Launch with `CK3ACCESS_ANY_BUILD=1` in the game's environment (research only), wait out the first run's file
   check at the main menu, then the regression walk (`dev-loop` skill). Differences the patch itself made (the
   multiplayer checksum is masked already; an Encyclopedia entry) are read and then recorded.
5. Only then add the new UUID to `kVerified` (`src/mac/game_build.cpp`).

## Windows

Only when the user calls for Windows to be brought level (`.claude/rules/windows.md`, "Mac first"); otherwise the
Windows rows stay on their build and this section waits.

1. `vmps tools/win/copy_exe.ps1` (the new exe and its identity, to `build/windows-new/`).
2. `uv run tools/win_rows.py port build/windows-new/ck3.exe --write`: it matches every function the rows call by
   its own bytes with every address in them left out, carries globals over by the same instruction of a function
   that refers to them, rewrites `src/win/game_binding.cpp`, and files the folders itself (the old build's moves to
   `build/windows-<its Steam build>/`, never deleted).
3. A function whose code changed is not matched: find it again by hand, with the Mac as the guide
   (`uv run tools/win_match.py build` first; `binary-research` skill, "Windows"). `probes/win/console.cpp` holds
   addresses of its own.
4. `uv run tools/win_rows.py` (the row check), `vmps tools/win/build.ps1`, then in the VM (only when the user has
   asked for it), with `CK3ACCESS_ANY_BUILD=1` until the build is added: **`ck3.py --win core rowcheck`** at the main
   menu, then `walk.py --win load` and `rowcheck` again in the walk save. It exercises every kind of row in the
   running game in seconds, each against something only the true place gives (a class, a same object, a 0 or 1),
   and prints PASS, FAIL or SKIP per row (`src/game/rowcheck.cpp`; a row with no check yet: add one there). The
   screens themselves are the Mac's code, checked by the replay, so the full in-game walk on Windows (an hour and
   more in the VM) is not part of a catch-up; the front end's `walk.py --win only ...` (a few minutes) is.
5. Add the new build to `kVerified` in `src/win/game_build.cpp`, replacing the old one (its rows are gone).

## After

- `uv run tools/check.sh`, a devlog entry, `docs/status.md` ("The game build"), and a commit.
