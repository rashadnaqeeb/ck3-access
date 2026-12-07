# What the Windows build still needs

The Windows side exists since 2026-11-18 (docs/devlog.md, "Windows" and "Windows, the second day"): the loader, the
core and the whole binding build and run in the game in the "Windows 11" VM, the mod reads and operates the main
menu there, hands its lines to NVDA, gets in without a launcher, and was carried across a game patch. This is what
is still open. Add an item when a Mac change creates one; remove it when Windows has it.

Since 2026-11-19 work is Mac-only (`.claude/rules/windows.md`, "Mac first"): this list grows with the Mac and is
worked through only when the user calls for Windows to be brought level.

- **Speech through NVDA.** With `prism.dll` in the install folder (tools/win/build.ps1 says where it comes from)
  the core reports "backend NVDA" and NVDA took every line handed to it (`core status`: lines handed, lines
  refused); `tools/win/run.ps1 -Play` starts it for a person.
- **A player's install on an ordinary x64 PC.** `tools/win/build.ps1 -Proxy` puts the loader beside `ck3.exe` as
  a stand-in `winmm.dll` with System32's own as `winmm_orig.dll`, and on the Windows-on-ARM test machine the game
  started directly then has the mod in it (LIVE 2026-11-19). NOT TRIED: an x64 PC; the game started through
  Steam and Paradox's launcher instead of directly; a Windows update replacing winmm.dll under the copy. Not
  built: an installer, or a release archive, that does those two copies and brings `prism.dll` and `locale\`.
- **The launcher, `CK3Access.exe`** (2026-11-19): built by `tools/win/build.ps1` into the install folder, self-test
  `uv run tools/launcher_selftest.py --win` passing, a real Play checked in the VM. It loads the loader into the
  game itself (a suspended start and a remote thread, as `ck3access_launch.exe`), so a player's install needs no
  stand-in winmm.dll when the game is started from it. NOT TRIED: an x64 PC; whether antivirus objects to that way
  of loading; Steam's launch options pointing at it. The VM's renderer needs `CK3ACCESS_LAUNCHER_GAME_ARGS=-dx11`
  (next item).
- **A game started for a person takes the settings file's renderer.** With a user folder shared between a Mac
  and a Windows install the Mac's "Vulkan" crashes the Windows game at start; `tools/win/run.ps1` passes `-dx11`.
  A machine-specific matter, noted because it looks like the mod's doing and is not.
- **A hang at Exit to Desktop, seen once** (2026-11-19, devlog): not reproduced in two runs. If it comes back, a
  dump of the process is the next step (`rundll32 comsvcs.dll,MiniDump`, or a debugger in the VM).
- **Closing the game by its window crashes it in the VM, with no mod in it** (2026-11-19: an access violation,
  Paradox's crash reporter comes up). Exit to Desktop does not. Not the mod's; noted so nobody chases it.
- **Speed in the VM.** The game draws 6 to 13 interface frames a second there and the mod is called about 10
  times a second (`core status` prints both since 2026-11-19); the same loader in the self-test's stand-in
  program is called 40 times a second. So it is the game's own pace under emulation, not the mod's timer. On a
  real PC: look at `core status` once.
- **An unknown build's one line is in English.** On Windows the game's language is read through a row, and an
  unknown build has no rows. (The Mac asks a function by name and says the line in the game's language.)
- **The sections (2026-11-19)**: the Windows walk's readings of New Game, Load Game, Join Game and the three Host
  Game pages need recording again (`walk.py --win record ...`, after reading the diff). The loading screen of a
  game starting has not been seen there.
- **The front end's rows** (`at.app_idler`, `frontend_idler_gfx`, `idler_gfx_handler`, `handler_load_view`,
  `load_view_listed`; the Mac's say what each was read from): not found on Windows. Until they are,
  `frontend::saves_listed()` cannot answer there and the main menu reads Continue as it shows: "disabled, No Save
  Game found" for about a second each time the menu comes back.
- **The start-up and the main menu's waits, changed 2026-11-19**: PASS in the VM the same day ("Loading", Down
  said it again, "Main menu", Continue; the first set of surfaces read there already showed one view). Not seen
  there: the typing and the Encyclopedia's frame waits.
- **Probes** are not built for Windows (`tools/win/build.ps1` builds none, and `probes/game.h` is the Mac's).
  `core layers` and `core dump` do what the `tree` probe is used for, and `core click NAME` what the `click`
  probe is (it is how `ck3.py --win quit` presses Exit to Desktop).
- **The screenshot** (`game::screenshot`, dev only): its three functions are not bound on Windows.
- **ONE GAME AT A TIME, AND NEVER START THE MAC GAME WHILE THE WINDOWS ONE RUNS.** They share one Steam account.
  On 2026-11-18 the Mac game was started with the Windows game up in the VM: Steam logged the Mac's client off
  ("Logged In Elsewhere", connection_log.txt 17:32), the Mac game showed "No Save Game found" (the saves are
  Steam Cloud saves), and the Mac's Steam client then failed to log back on by itself. That reaches past the
  game into the user's Steam session. Before `ck3.py launch`: the Windows game stopped. Before
  `ck3.py --win launch`: the Mac game quit.
- **The game's 1.21.0.3 and 1.21.1.1 patches** (Steam builds 26785313 and 27144411): the Mac is carried over; the
  Windows exe has not been checked against either (the `game-patch` skill's Windows half).
- **The game's keyboard shortcuts run by the mod** (`keys::give_shortcut`, 2026-11-20): the Windows rows for
  `PdxGuiAccessShortcutManager` and `CPdxGuiShortcutManager::CheckKeyboardShortcuts` are not found, so
  `game::run_shortcut` says no there.
- **The game session (2026-11-20)**: `binding::Session` (`IsManuallyPaused`, `IsPausedByEvent`,
  `GetCurrentGameSpeed`) has no Windows rows: `Shift+T` there says the date only, and the pause and speed keys
  work but say nothing after.
- **The text engine (2026-11-20)**: `binding::TextEngine` (`CScopedGameStateLock` C1/D1, `PdxDataLocalizeEx` with a
  `CCharacter`) has no Windows rows: the hub there has no ruler row and names some windows and resources by nothing.
- **The right-click (2026-11-20)**: `Gui::on_right_click` (`CPdxGuiButtonBase::OnRightClick`) has no Windows row:
  `Delete` and `Backspace` dismiss nothing there.
- **The toasts (2026-11-20)**: `binding::Toasts` and the layout's `ingame_views`, `toast_view`, `toast_count` have no
  Windows rows: toasts there are not opened as a pop-up and hide themselves after the game's 11 seconds.
  `Toasts::ingame_handler` is also what `game::hud::in_game` asks (2026-12-01): without its row Windows still tells
  a game being played by the HUD's `ingame_topbar`, which an interface mod could rename.
- **The mod's settings file (2026-12-01)**: `platform::user_folder()` is `%APPDATA%\CK3Access` on Windows; never
  run there (the folder is created at the first change).
- **The views behind the windows (2026-12-01)**: `at.view_widget`, `frontend_views`, `frontend_view_count`,
  `window_views` (EIngameView per class), `character_traits_limit`, the paths to the windows kept elsewhere
  (`main_view_settings` to `pdx_array_count`), the dialogs' (`frontend_gfx_popups`, `dialog_widget`, and
  `binding::is_dialog`, a dynamic cast from CUpdateable to CGameDialog, which returns false there) and
  `Toasts::application` have no Windows rows: the screens there find their windows by name, as before (a dialog of
  another name than dialogs.gui's four goes to the fallback), and the character window's Traits group reads only the
  traits shown.
- **The loader's fault report (2026-11-20)**: the Mac's names the faulting pc and return address; the Windows guard
  does not yet (`src/win/loader.cpp`). `Services::guarded` (abi 5) is shared and builds there, not tried in the VM.
- **Format links (2026-11-20)**: `Gui::text_tag_at`, `local_to_screen`, `tooltip_tag_kind`, `text_layout`, `is_text_gfx`,
  the layout's `widget_size`, `text_gfx_data` and the tooltip event's position have no Windows rows: `tooltip:` links (a merged message's "2
  others") are not followed there.
- **Lists of characters (2026-11-20)**: `binding::CharacterLists` and the layout's `grid_model`, `collection_array`,
  `list_item_*` (traits included, with `CharacterLists::trait_name`), `database_*`, `character_id`, and `grid_items`, `grid_item_count`, `grid_flip` have no Windows rows:
  a list of characters there is read as the plain rows of its built entries (`game/character_list.h` answers nothing).
- **Hover states (2026-11-20)**: `Gui::trigger_state` (`CPdxGuiWidget::TriggerAnimation`) has no Windows row: the
  character window's customize, memories, lifestyle and inventory buttons stay hidden there.
- **Sort options of a character list (2026-11-20)**: the layout's `list_sorted_items`, `list_sort_options`,
  `sort_option_size` have no Windows rows: only the skill headings sort there.
- **Sounds (2026-11-20)**: `binding::Audio` (`CPdxAudio2::AccessInstance`, `PlaySfxEvent`) has no Windows rows: the
  mod's own screens (Alerts, Messages, Resources, In progress) open and close silently there.
- **Memories' sort order (2026-11-20)**: the layout's `memories_view` and `memories_descending` have no Windows rows:
  the sort-order button there says no order.
- **Clickable words (2026-11-20)**: `Gui::click_tag` (NClickableTag::ClickableTagCallback) has no Windows row:
  Enter on a text with a clickable name does nothing there, nor does Enter on the map's own place (`open_tag`, the
  title's view, 2026-11-22).
- **The map (2026-11-21)**: `binding::Map` and the layout's `state_provinces` to `camera_step` (provinces, titles,
  templates, adjacencies, the camera, the regions and the framing defines) have no Windows rows: the hub's Map stop
  there says the map cannot be read. `binding::Orders` and the layout's selection, unit and movement rows likewise:
  no March here there.
- **The title picks (2026-11-21)**: `binding::TitlePicks` and the layout's `grant_titles_view` to `pick_item_title`
  have no Windows rows: Grant Titles and Revoke Title there have the map with no pick row and no "In the list".
- The snapshot command and the replay (`src/app/snapshot.cpp`, `tests/replay`, 2026-11-21) have not been built or
  run on Windows; the replay's stand-in keys copy the Mac's rule for Command.

