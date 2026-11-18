# What the Windows build still needs

The Windows side exists since 2026-11-18 (docs/devlog.md, "Windows"): the loader, the core and the whole binding
build and run in the game in the "Windows 11" VM, and the mod reads and operates the main menu there. This is what
is still open. Add an item when a Mac change creates one; remove it when Windows has it.

- **Getting in on a player's machine.** The loader is built as a proxy `version.dll` (`tools/win/build.ps1 -Proxy`
  installs it beside `ck3.exe`), but on the Windows-on-ARM test machine the game came up with System32's
  VERSION.dll already loaded and never looked at the proxy; the dev runs there use `ck3access_launch.exe`, which
  injects the loader. NOT KNOWN: whether the proxy takes on an x64 PC. If it does not, a player needs a launcher
  (a Steam launch option of the form `"...\ck3access_launch.exe" %command%`), or another DLL to stand in for.
- **Speech.** `src/app/speech.cpp` loads `prism.dll` from the install folder; no Prism library has been put there
  and nothing has been said aloud on Windows. A muted run makes no call into Prism (as on the Mac).
- **The exit hang.** On the Mac the game hangs at exit once a tag tooltip widget exists, and the loader clears a
  global first (`Services::zero_at_exit`). Windows: not known whether it hangs; `zero_at_exit` does nothing there
  (a DLL's atexit runs after the exe's destructors, so the Mac's way would not work), and the global is not
  found. The dev client kills the Windows game instead of quitting it.
- **The tick rate.** The timer is called by the game's own message pump, and in the VM that was about 8 times a
  second with the game not in the foreground (60 on the Mac). Find out whether that is the VM, the emulation or
  the game sleeping while unfocused, on a real PC.
- **The renderer.** The game takes its renderer from `pdx_settings.txt`; with a user folder shared between a Mac
  and a Windows install the Mac's "Vulkan" crashes the Windows game at start. `tools/win/run.ps1` passes `-dx11`.
  A machine-specific matter, noted because it looks like the mod's doing and is not.
- **Probes** are not built for Windows (`tools/win/build.ps1` builds none, and `probes/game.h` is the Mac's).
  `core layers` and `core dump` do what the `tree` probe is used for.
- **The screenshot** (`game::screenshot`, dev only): its three functions are not bound on Windows.
- **A check of the Windows rows** like `tools/layout_check.py` for the Mac's: the rows in
  `src/win/game_binding.cpp` say how each was found, but nothing reruns that. On the next game build every RVA
  moves; `tools/win_find.py` and the anchors named in the rows are the way back.
- **ONE GAME AT A TIME, AND NEVER START THE MAC GAME WHILE THE WINDOWS ONE RUNS.** They share one Steam account.
  On 2026-11-18 the Mac game was started with the Windows game up in the VM: Steam logged the Mac's client off
  ("Logged In Elsewhere", connection_log.txt 17:32), the Mac game showed "No Save Game found" (the saves are
  Steam Cloud saves), and the Mac's Steam client then failed to log back on by itself. That reaches past the
  game into the user's Steam session. Before `ck3.py launch`: the Windows game stopped. Before
  `ck3.py --win launch`: the Mac game quit.
- **The self-test** (`tools/mac/selftest.sh`) has no Windows twin.
