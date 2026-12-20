# What the Windows build still needs

Windows was brought level with the Mac on 2026-12-08 (game 1.21.1.1, Steam build 27144411; devlog): every row of
`game/binding.h` the Mac has, Windows has, and both walks read every screen there as on the Mac. This is what is open
since, and what one machine cannot show. Add an item when a Mac change creates one; remove it when Windows has it.

Since 2026-11-19 work is Mac-only (`.claude/rules/windows.md`, "Mac first"): this list grows with the Mac and is
worked through only when the user calls for Windows to be brought level.

## Not tried, for want of the machine

- **An ordinary x64 PC.** Everything here was seen in the Windows-on-ARM VM only. There: the stand-in `winmm.dll`
  (`tools/win/build.ps1 -Proxy`), the launcher `CK3Access.exe` and whether antivirus objects to its way of loading,
  Steam's launch options pointing at it, the game started through Steam and Paradox's launcher, a Windows update
  replacing winmm.dll under the copy, `core status` once for the pace.
- **An installer or a release archive** (the core, the loader, the launcher, `prism.dll`, `locale\`): not built.

## Not done

- **Probes**: only `console` is built for Windows (`probes/win/console.cpp`, one game build's addresses in it: after a
  game patch it says so and needs them found again). `core layers`, `core dump`, `core views` and `core click NAME` do
  what the `tree` and `click` probes are used for.

## Worth knowing

- **A game started for a person takes the settings file's renderer.** With a user folder shared between a Mac and a
  Windows install the Mac's "Vulkan" crashes the Windows game at start; `tools/win/run.ps1` passes `-dx11`, the
  launcher takes `CK3ACCESS_LAUNCHER_GAME_ARGS=-dx11`. This machine's matter, not the mod's.
- **The VM reads the saves over a shared folder**: the main menu has no rows, and Save Game and Load Game do not open,
  until the game has listed them, half a minute at times.
- **A hang at Exit to Desktop, seen once** (2026-11-19, devlog): not seen since. If it comes back, a dump of the process
  is the next step (`rundll32 comsvcs.dll,MiniDump`, or a debugger in the VM).
- **Closing the game by its window crashes it in the VM, with no mod in it** (2026-11-19). Exit to Desktop does not.
- **NVDA can die in the VM by itself** (2026-12-08, in the IBMTTS add-on's audio code): the mod then speaks through
  OneCore. `core status` names the backend; look whether nvda.exe runs before looking at the mod.
- **ONE GAME AT A TIME, AND NEVER START THE MAC GAME WHILE THE WINDOWS ONE RUNS.** They share one Steam account. On
  2026-11-18 the Mac game was started with the Windows game up in the VM: Steam logged the Mac's client off ("Logged
  In Elsewhere"), the Mac game showed "No Save Game found" (the saves are Steam Cloud saves), and the Mac's Steam client
  then failed to log back on by itself. Before `ck3.py launch`: the Windows game stopped. Before `ck3.py --win
  launch`: the Mac game, and any other Steam game the user is playing, quit.
- **The VM game beside a running Mac game: the VM offline and its own user folder** (LIVE once, 2026-12-20, devlog).
  The VM's only network card cut (`prlctl set "Windows 11" --device-set net0 --disconnect`, back with `--connect`):
  `prlctl exec`, `vmrun`, `vmps` and `ck3.py --win` all still work (they go through Parallels Tools, not the
  network). The VM's Steam in offline mode: `steam.exe -shutdown`, then `"WantsOfflineMode"` and
  `"SkipOfflineModeWarning"` set to `"1"` in `C:\Program Files (x86)\Steam\config\loginusers.vdf` (edit it while
  Steam is down: Steam rewrites it on exit; the account is remembered, `RememberPassword` 1), then start Steam; its
  bottom bar says OFFLINE MODE. The plain `ck3.exe` then ran to its main menu with every DLC mounted while the Mac
  game sat at its menu, and the Mac's Steam was not touched (nothing new in its `logs/connection_log.txt`). Offline
  Steam does not patch the game: bring it online (the two values back to `"0"`, or Steam's Go Online, with the network
  connected) only while no CK3 runs on either machine, let it update, and go offline again before a test.
- **The game's user folder is chosen by `-userdir=<path>`**, then a `userdir.txt` in the game folder, then the
  default (`StartVFS`: `CPdxCommandLine::HasOption("userdir")`, `VFSGetCustomUserDir("userdir.txt")`, an absolute
  path created; read statically in the Mac binary, the same strings are in `ck3.exe`). The launcher's
  `gameDataPath` is the launcher's alone: `ck3.exe` has no such string. LIVE: `-userdir=C:\Users\rashadnaqeeb\AppData\Local\CK3Access\userdir`
  got `pdx_settings.txt`, `logs\` and the rest on the VM's C: drive. Not used by the tools yet: `tools/win/run.ps1`
  and `ck3.py --win` (`USER`, its logs and `dlc.py`) still use the shared folder. A new user folder has no saves
  (Continue and Load greyed; offline Steam brings no cloud saves) and no `dlc_load.json`.
- The in-game views (2026-12-20): the Mac's `kWindowViews` now lists every view `CIngameInterfaceHandler::Setup()`
  stores (175); the Windows table still has the first fourteen, so a screen known by a newer view finds its window
  by name there.
- A council seat's candidates (2026-12-20): `council_potential` (CPotentialCouncillorWindow inside CCouncilWindow,
  `CCouncilWindow::CCouncilWindow`) has no Windows row: the window falls to the fallback there, which reads it, with
  the table's Assign column.
- A push button's frame (2026-12-20): `push_gfx_sprite` and `sprite_frame` (`CPdxGuiGfxTypePushButton::SetProperty`,
  `CPdxGuiImageSprite::SetFrame`) and `gfx_sprite` have no Windows rows: an interaction's round options are read
  there as plain texts and buttons.
- An icon's frame (2026-12-20): `image_gfx_sprite` (`CPdxGuiGfxTypeImageSprite::SetProperty`) has no Windows row: the
  council's skills are said as bare numbers there ("17", not "Diplomacy 17").
- A grid built whole (2026-12-20): `grid_in_view_only` (`CPdxGuiGridBox::GetVisibleSlots`) has no Windows row:
  `game::build_whole` does nothing there, and a window that uses it (the decisions) reads only the entries in view.
- A widget's screen position (2026-12-20): `map_to_screen` (`CPdxGuiWidget::MapLocalPositionToScreenPosition`) has
  no Windows row: `game::screen_position` says {-1, -1} there, and the lifestyle's perks are read in the game's
  list order instead of the picture's.
