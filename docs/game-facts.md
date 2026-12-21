# Game facts

What is known about the game's insides, for whoever touches `src/game` or models a screen. Mac build 1.21.0; read
statically, and where marked LIVE confirmed in the running game (2026-11-18 unless dated otherwise). Evidence and
method are in `docs/re_mac_binary.md`. This was a section of CLAUDE.md until 2026-11-18, when that file had grown
past what is worth loading into every session; a new durable fact about the game goes HERE, with the function or
file it was read from and whether it was seen live.

- Crusader Kings III 1.21.0 "Florin", Steam app 1158310, build id 26622941, when this file was begun; 1.21.2
  (build 27406151) since 2026-12-20, and `src/mac/game_build.cpp` lists every build verified since. Install:
  `~/Library/Application Support/Steam/steamapps/common/Crusader Kings III`. `uv run tools/gamepath.py` prints the
  install, the binary and the build's identity. Paradox ships its source revisions beside the game (`titus_rev.txt`,
  `clausewitz_rev.txt`; "titus" is CK3): equal revisions on two platforms mean the same source.
- The executable is `binaries/ck3.app/Contents/MacOS/ck3`, a 904 MB universal Mach-O (x86_64 + arm64). This Mac runs
  the arm64 slice (UUID AAE77BB2-99BF-3496-B8B9-F3FE260CC8C0 on 1.21.0: the value the version gate compares,
  `src/mac/game_build.cpp`).
- **It is not stripped.** 2,488,000 named symbols in the arm64 slice (919,525 functions, 51,518 vtables, named
  globals), full C++ signatures, plus a debug map giving 598,627 functions their source file and exact size. No
  DWARF: no struct layouts, so member offsets still come from reading a named function's code. Inlined functions
  (most one-line getters) have no symbol.
- Engine: Clausewitz + Jomini, C++, statically linked. The widget toolkit is `clausewitz/pdx_gui` (`CPdxGuiWidget`
  and 129 more `CPdxGui*` classes, `CPdxGuiContext`); CK3's own windows are `source/interface`. No Lua, no managed
  runtime, no accessibility layer of any kind.
- Reaching things (LIVE): `PdxTools::GetGuiContext()` returns the global GUI context (`GuiContextGUI*` is a
  `CPdxGuiContext*`); the context's root widget is at +0xb0 and the root's children are the layers (`_layer_`,
  `windows_layer`, `console_layer`, `cursor_layer`...); `CApplication::AccessInstance()` the application. Widgets: `AccessParent()`, virtual
  `GetText()` on text widgets, `GetTooltip()`, `GetWidgetInfo(CUTF8String&)` (the game's own text description of a
  widget), `CPdxGuiButtonBase::OnClick(SKeyModifiers const&)`. Context: `SendEvent`, `SetFocusWidget`,
  `AccessWidgetByWidgetId`, `AccessActiveTooltip`, tooltip added/removed callbacks, `AddEventFilter`. Console:
  `CConsole::RunCommandNow(CString const&)`.
- Input: SDL 2.26.5, statically linked (Windows uses SDL too). LIVE: the game installs no SDL event filter of its
  own, and a filter of ours dropped one pushed key while passing another. Path: `SDL_PollEvent` in
  `CSdlEvents::HandlePdxEventsNormal` -> `CGameInterfaceHandler::QueueInput` -> `CGameInterfaceHandler::HandleInput`
  -> `CPdxGuiContext::HandleInput`. `SDL_SetEventFilter`, `SDL_AddEventWatch` and `SDL_PushEvent` are present.
- Frame (LIVE, from `sample`): the game's logic and GUI run on the MAIN thread: `main` -> `CPdxApplication::Run()` ->
  `CPdxLegacyApplicationRunner::Update(double)` -> `CApplication::UpdateOneFrame(bool)` ->
  `CJominiApplication::UpdateOneFrameInhertited()` -> the current idler (`CFrontendInterfaceIdlerGfx::UpdateOneFrame()` at
  the main menu). Rendering is a separate "Render Thread" (Vulkan through MoltenVK). The game keeps updating while it
  is not the front app, and its event pump drains the main dispatch queue, so `dispatch_async` to the main queue runs
  code on the game's thread between frames with no hook at all.
- The root's layers, bottom to top (LIVE): `_layer_`, `bottom_bottom`, `bottom`, `windows_layer`, `hud_layer`,
  `royal_court`, `middle`, `events`, `toasts`, `top`, `tutorial`, `frontend`, `confirmation`, then the console and
  cursor layers. The front end's views are children of `_layer_`, one visible at a time (`mainmenu_panel_bottom`,
  `mainmenu_load`, `frontend_bookmarks`, `load_screen`...). The game's windows are `CPdxGuiWindow` objects, mostly
  in `confirmation` (`jomini_settings_window`, `game_rules`, `achievements_window`, `save_game_window`) and
  `windows_layer`; in a game the HUD is panels in `bottom` and `hud_layer` (`bottom_bar`, `ingame_topbar`...).
- A window can be visible for a moment while the game starts (`mainmenu_mp_game_setup` was), and siblings can share
  a name (a list's rows; two `button_checkbox`): a path of names alone is not a unique key.
- **The game's start, and leaving a game, LIVE 2026-11-19 (Mac).** For the first ten seconds or so of a launch there
  is no GUI context at all (the `tree` probe: "no GUI context"), though the game draws its first loading screen
  ("Initializing Game...", `gui/preload/frontend_loadingscreen.gui`): that screen cannot be read. When the context
  appears, and again on Exit to Main Menu from a game (no loading screen there), the game builds its front end:
  four or five of its views show at once (`mainmenu_panel_bottom`, `JominiMultiplayerView`, `mainmenu_load`,
  `frontend_bookmarks`, `JominiFrontEndCreditsView`) with several windows (`JominiServerBrowser`,
  `mainmenu_mp_game_setup`, `save_game_window`, `login_window`), for 0.1 to 3.8 seconds, sometimes with a moment of
  nothing at all, before only the main menu is left. A normal change of view shows two at once while one fades into
  the other, never more. `src/app/surface_screen.cpp` reads nothing while three or more show, and logs how long it
  took.
- **The front end's own objects** (read whole 2026-11-19, Mac; the rows are `src/mac/game_binding.cpp`): the
  application's current idler, at the main menu a `CFrontendInterfaceIdler`; its gfx object; in that the
  `CFrontEndInterfaceHandler`, which makes and holds every view (main, multiplayer, load, game setup, MP game
  setup, credits; `HideAll` hides them, `SetActiveView(EFrontEndView)` shows one); the `CFrontEndLoadView`'s byte
  "the list of saves has been read" (`CanDoContinue` = that byte and a non-zero count). LIVE: the byte is clear for
  about a second each time the main menu comes back, then set (`core frontend`).
- **The loading screen** (`_layer_/load_screen`, `gui/frontend_loadingscreen_savegame.gui`, LIVE for a new game):
  `load_status_text` is the progress ("Generating world from history: 37%", then "Loading: 33%", changing several
  times a second) and `load_tip_text` the tip (`[GetLoadTip]`: a game concept with its text, or a quote; it
  carries links). About ten seconds for a new game on this Mac; event windows and the HUD come up as it goes.
- The game data binding functions .gui files call are named too (14,175 `DelegateFunction<...>` instantiations carry
  the real `&Class::Method`). 581 .gui files ship under `game/gui`, `jomini/gui`, `clausewitz/gui`.
- Signing: the game is ad-hoc, linker-signed, no hardened runtime, no entitlements. LIVE: `DYLD_INSERT_LIBRARIES` on
  the game binary works, and the game runs normally when started directly, without its launcher. The launcher (`launcher/dowser`) IS hardened, so the variable must be set on the game
  itself, not the launcher. The launcher runs the game as `ck3 -gdpr-compliant`; `steam_appid.txt` is beside the
  binary. `game/_commandline_options.info` documents the options (`-debug_mode`, `-continuelastsave`,
  `-loadsave=`, `-skip_checksum`, `-disable_encyclopedia`, ...).
- User folder (saves, settings, logs, the game's mod list): `~/Documents/Paradox Interactive/Crusader Kings III`
  (`pdx_settings.txt`, `logs/game.log`, `logs/error.log`, `logs/system.log`). Created by the first run on 2026-11-18.
  `~/Documents` is shared with the Windows VM, so a Windows copy of the game run there would use the SAME folder.
- Layout, Mac arm64 1.21.0 only, LIVE (a tree walk built on these matched the game's own `GetWidgetInfo` output): `CString` / `CUTF8String` are libc++ `std::string` (24 bytes);
  `CPdxArray<T, int>` is a data pointer with the count 12 bytes in; `CPdxGuiWidget` flags +0xd0 (0x2 disabled, 0x8
  hidden), parent +0xe8, children +0xf0 with count +0xfc, name +0x1b0, tooltip object +0x1e8, type token +0x388;
  `CPdxGuiTextWidget` text +0x428 (virtual `GetText`, slot 75). Each is listed with the function it was read from in
  `docs/re_mac_binary.md`; the probes keep them in `probes/game.h`.
- Controls (LIVE; members and sources in `docs/re_mac_binary.md`, read by `probes/ctl.cpp`): a check box is a
  `CPdxGuiCheckButton` (checked flag); a slider is a `CPdxGuiScrollBar` (value, min, max, step), and so is the
  scroll bar of a `CPdxGuiScrollArea`; a dropdown is a `CPdxGuiDropdown` (chosen index, expanded flag); a text field
  a `CPdxGuiEditbox`. A tab or any button with a `down = ...` state keeps it in the object that DRAWS it
  (`CPdxGuiGfxTypeTogglePushButton`, reached through the widget), not in the button.
- **State bound to the game's data arrives a frame late** (LIVE): straight after a click a check box's flag is
  unchanged, straight after a slider step the value text beside it is the old one, and a clicked tab is not yet
  `down`. Never read a state back in the same call that changed it: watch it and speak the change when it comes.
- A dropdown's rows exist only while its list is open, and not yet in the call that opens it (they were there on
  the next tick). A row's button has `button_trigger = none`: `OnClick` on it does nothing, the dropdown chooses
  through `CPdxGuiDropdown::ItemSelected(widget, {0, index})`, which also closes the list (LIVE).
- **A grid builds widgets only for what is in view** (LIVE): a `fixedgridbox` (`CPdxGuiFixedGridBox`, on
  `CPdxGuiGridBox`) fed from a data model had 8 children for the 86 game rules. What is scrolled out of view does
  not exist as widgets, so a long list is read from the game's data, not from the screen, and the game's list is
  scrolled to follow focus (`game::scroll_grid_to`). Expect this in every long list of the game (characters,
  titles). Game Rules is the model: `src/game/rules.h`.
- **The data behind a grid** (LIVE 2026-11-20, probe `grid`): `CPdxGuiGridBox::GetDataModel` is the first member of
  a holder at +0x410. A list of characters (about fifty windows: `CharacterSelectionList.GetList`, lists.gui) is a
  `CPdxGuiDataModelCollection<CPdxArray<SCharacterListItem*, int>&, SCharacterListItem*>` (checked by its vtable),
  whose +0x78 is the list's sorted, filtered array (`CCharacterSelectionList`+0x48; data pointer, count +0xc). An
  entry (`SCharacterListItem`) holds its list at +0 and its character's id at +8; the id leads to the character
  through `TPdxRef<CCharacter>::_pDatabase` (entries of 16 bytes at +0x20, count +0x2c, the object at +8, its id
  at +0x18). The list is built on a task (`IsBuildingList`; the grid is hidden meanwhile). The grid's BUILT entries
  are its array at +0x3d0 (count +0x3dc) of {slot (column, row; swapped when +0x3f1 is set), widget}. The text
  engine reads any character with CHARACTER bound: `[CHARACTER.GetSkill( 'diplomacy' )]`, `GetAge`,
  `GetRelationToString( GetPlayer )` ("Your Aunt"), `GetUINameNoTooltip`, `GetFaith.GetNameNoTooltip`; it has no
  function that lists a character's traits, but an entry holds the traits it shows (`SCharacterListItem`+0x70, a
  `CPdxArray<CTrait const*>`), each named for its character by `CTrait::GetNameNoTooltip(CCharacter const*)` (LIVE
  2026-11-20: all 18 courtiers, the two aged 2 with none). A list's skill sort button shows its sort arrow as its
  last icon child.
- A `dynamicgridbox` (`CPdxGuiDynamicGridBox`) is the opposite (LIVE): it builds a widget for every entry. The
  Encyclopedia's All Pages list has 5,801 children, and a sanity cap of 5,000 in `game::children` once made that
  list silently empty: a cap against garbage must sit far above anything the game does.
- The game's Encyclopedia search is loose, not a filter: "zzz" kept 20 of the 21 governments and reordered them.
  A changed list is not proof of a match.
- Game Rules (LIVE; `probes/rules.cpp`): `CInterfaceApplication::AccessInterfaceInstancePtr()` then
  `AccessGameRules()` is the window's object, `CJominiGameRulesGui`; its `AccessVisibleSettings()` lists pairs of a
  `CGameRule` and its chosen `CGameRuleSetting`; `GetName()` / `GetDescription()` return a `CString` by value;
  `CGuiGameRule::Next()` is the window's arrow. A choice is pending until Apply. Escape closes without applying,
  and the window still shows the unapplied choices when it opens again.
- A function of the game that returns a `CString` by value can be called through a function pointer whose return
  type is `std::string` (same library, same allocator: the game defines no `operator new` of its own).
- **"Which one is chosen" is often not a widget state** (LIVE): the chosen year and bookmark on New Game are lit by
  a texture layer, their buttons' drawing class has no `down` flag, and the only trace is the widget flag the .gui
  file binds to the same test (`alwaystransparent`, `game::mouse_through`). Look at the picture, then at what the
  .gui file binds to the same expression. Three classes draw buttons: the toggle button (tabs in Settings), the
  ordinary button's (`game::pressed_in` reads both), and the plain push button, which has no such state. But a plain
  push button may draw a frame the .gui file binds (`button_radio`'s `frame = "[BoolTo1And2(...)]"`): `game::frame`
  reads it (its sprite at +0x80 of the drawing object, the frame at +0x94 of that; LIVE 2026-12-20, 2 chosen, 1 not).
- **Icons in text** (LIVE 2026-12-20): most of the game's inline icons sit inside a concept tooltip whose key ends in
  `_i` (`TOOLTIP:GAME_CONCEPT,dread_i` around `@dread_icon!`); the concept without `_i` names it
  (`game_concept_dread`). The game often writes the name after the icon too (`Use a [hook_i] [hook]`).
- A tooltip can be wrong in the game itself: Start on New Game says to choose a character while one is chosen
  (`CFrontEndGameSetupView::PlayTooltip`, the test is inverted). A tooltip the mod reads aloud unasked must be
  true; read the function behind a tooltip that contradicts the screen, and leave it out if the game is wrong.
- The game's own words (LIVE): `LocalizeStringView(CPdxStringView const&)` returns the stored text for a
  localization key in the current language (`game::localize`). Use it for a plain sentence the game keeps under a
  key before adding a string of the mod's own in nine languages.
- Text fields (LIVE): `CPdxGuiWidget::SetFocus(6)` on a `CPdxGuiEditbox` gives it the keyboard as the game does for
  its own save-name field; it then takes typed text even with the game in the background. The caret is a member
  (characters, not bytes); the context's focus widget is a member too. `SetFocusWidget(null)` ends it.
- **A password field must never be read from its member.** The field keeps what was typed at the ordinary text
  offset and a starred copy beside it; only its virtual `GetText` returns the stars (read statically, three
  functions whole; `docs/re_mac_binary.md`). `game::raw_text` goes through the virtual: keep it so, and never add
  a direct read of an edit box's text. Not seen live: that needs the player logged out of their Paradox account.
- The small dialogs (`game/gui/shared/dialogs.gui`): `basic_info_popup`, `basic_confirmation_popup`,
  `basic_image_info_popup`, `rename_popup`, all a `header_text`, a `description`, then `decline_button` and
  `accept_button`, plus a full-screen button behind that means Cancel.
- Settings (`jomini_settings_window`, `game/gui/settings/setting_types.gui`) is used from the main menu and in
  game. The page tabs are data-model buttons; the list is `settings` > `settings_grouping` (a title text and a
  `grouping_gridbox`) > pairs of `setting_title` (it holds the tooltip, and a "*" child when a restart is needed)
  and the control's holder (`setting_bool`, `setting_value`, `setting_enum`, `setting_callback`,
  `setting_string`). A `setting_enum` shows a dropdown, or a `segmented_control` (one button pair per option) when
  there is one option. Discard Changes and the restart note exist only while the page has changes.
- The game's language (read statically 2026-11-18; LIVE the same evening): the C function `LocalizeGetCurrentLanguage`
  (symbol `_LocalizeGetCurrentLanguage`, 13 instructions, no side effects) returns the current language as a C
  string from `CLocalizationManager::_pInstance`, or null before the manager exists. The string is `l_english`; the
  core strips the `l_` (`src/app/core.cpp`). `CSystemSettings::GetLanguage()` and
  `CLocalizationManager::SetLanguage(CPdxStringView const&)` exist too.
- Widget text is the game's formatted source, not plain text (LIVE): byte 0x15 opens a tag that runs to a space
  (`high`, `bold`, `V;`, `E;`, `TOOLTIP:GAME_CONCEPT,culture`) and 0x15 followed by `!` closes it; byte 0x16 opens an
  icon name closed by `!`. The mod needs a cleaner, and the `TOOLTIP:` tags mark the words that have their own tooltip.
- Tooltips without a mouse (LIVE): build a `CPdxGuiTooltipEvent` and pass it to
  `CPdxGuiContext::EventHelper(widget, widget, &event)`; the widget fills a `CPdxGuiTooltip` whose first pointer leads
  to the text (strings at +0x10, +0x28, +0x40) and whose +0x18 is a custom tooltip widget when there is one. This
  named every unlabeled icon button on the main menu. The tooltip holds counted references: run
  `CPdxGuiTooltip::~CPdxGuiTooltip()` on it when done. Layout and method: `probes/tip.cpp`.
- **A tooltip that is a widget is hidden and EMPTY until the game shows it** (LIVE): its texts are bound to data.
  Do what `CPdxGuiContext::UpdateActiveTooltip` does: `SetVisible(true, false)`, then
  `CPdxGuiDataManager::UpdateDataProperties(widget, tick)` (manager at context +0x3a0, tick +0x434), read, hide
  again. All in one call; the texts are there at once. The game keeps one such widget per kind and reuses it.
- A linked word (LIVE): the text carries `TOOLTIP:<tag>` (`GAME_CONCEPT,culture`,
  `GOVERNMENT_TYPE,feudal_government`); the game resolves a tag with
  `CPdxGuiContext::CallTagTooltipCallbacks(text widget, tooltip event, tag)`, which reaches
  `NTagTooltips::TagTooltipCallback` and its table of 87 tag kinds and fills the event with a tooltip widget
  (`GameConceptTooltipDefault`, `GovernmentTypeTooltip`; an unknown tag gets `DefaultTooltipWidget` showing the tag).
  **The text widget must be a real one: null faulted.** The tooltip's own texts carry further links. `probes/tag.cpp`.
- Activation (LIVE): a button holds three sets of callbacks (on press, on release, on click).
  `CPdxGuiButtonBase::OnClick(SKeyModifiers const&)` with a zero 4-byte modifiers value runs the click set and the
  click sound; the button's virtual `MouseButtonPressEvent` / `MouseButtonReleaseEvent` (slots 33 and 34) with an
  event whose +0x20 is the button (2 left, 4 right) and +0x24 the modifiers run all three. Neither checks the
  disabled flag (0x2): the caller must.
- **The click often belongs to an ancestor, not to the widget that looks like the button.** The main menu's Settings
  is a `button_group` (`CPdxGuiButtonGroup`, itself a button class) carrying `onclick = "[FrontEndMainView.OnSettings]"`
  around an icon button named `settings` and a text; clicking the inner button does nothing, clicking the group opens
  the window. The .gui file says where the `onclick` is (`game/gui/frontend_main.gui`): read it when modelling a
  window.
- Keys (LIVE): a key event pushed with `SDL_PushEvent` acts in the game while it is in the background (a pushed
  Escape closed the Settings window). The source form of the text tags is `#tag text#!` in the localization files.
- Windows exist before they are shown: at the main menu about 2,500 widgets exist and 246 are visible; a window such as
  `jomini_settings_window` or `game_rules` is a hidden subtree that becomes visible.
- Speech (LIVE, heard by the user): Prism 0.18.2 loaded inside the game speaks. As in the sibling mods, every `.dylib` in the install
  folder's `prism-plugins/` is added to Prism's registry before it starts (`prism_registry_builder_add_library`), and
  a plugin's backend outranks the built-in ones: that is how a screen reader that ships its own Prism plugin is
  reached. The plugin is a machine-local file or link, never in the repo. With no plugin Prism chose its built-in
  VoiceOver backend and reported success although VoiceOver was not running, so a success code is not proof of sound.

## A widget's death (read statically 2026-11-18; the check built on it runs live in every screen)

- `CPdxGuiWidget::DestroyWidgetInternal` (read whole): destroys the children last to first, tells the context
  (`CPdxGuiContext::WidgetDestroyed`), calls `SetParent(null)`, releases the drawing object and clears its pointer
  (+0xc8), and last sets bit 0x1 of the flags (+0xd0). `SetParent` (read as far as the store of the new parent)
  takes the widget out of the old parent's child array, decrements the count and stores the new parent (+0xe8).
- The object's memory is NOT cleared and keeps its vtable pointer until it is used again: "has a vtable" does not
  mean alive. `game::is_widget` tests the flag and that every ancestor up to the root lists the one below.

## Game state and threads (read statically 2026-11-18; the threads SAMPLED LIVE in a running game 2026-11-19, Mac)

- The simulation's data (characters, titles, the map) is guarded by ONE exclusive lock, and the interface takes it
  for part of every frame: `CScopedGameStateLock(EGameStateAccess, char const*)` and its three-argument form (both
  read whole) lock `(anonymous namespace)::GameStateAcquisitionMutex`, then `GameStateMutex`, then the Jomini
  application's recursive mutex at +0x1c0, release the first, and set a per-thread "has the lock" flag; a thread
  that already has it takes nothing (so it nests). The destructor (read whole) undoes it. The object is 0x48 bytes.
  `EGameStateAccess` 1 is read-only (it sets `g_HumansReadOnly`), and the two-argument form passes "sync status =
  access is 2".
- The interface's own frame is split around it: `CIngameInterfaceHandler::UpdatePostGameStateLock`,
  `CIngameInterfaceIdlerGfx::UpdateWithLockedGameState`, `CMapGraphics::UpdatePreGameStateLock` /
  `UpdateOnGameStateLockTaken` / `UpdatePostGameStateLock`; `NGameState::IsInterfaceWaitingForLock` exists.
- LIVE (`sample ck3 3`, a game running at Normal speed, 2026-11-19): the simulation runs on the thread named
  "Network/Session thread": `CJominiSession::InternalUpdateNetworkThreaded` -> `ProcessCommands` ->
  `CDailyTickCommand::InternalPreExecute` / `InternalExecute` -> `CGameState::HandleTurnTick` (the managers'
  `UpdateTurnTick`), under `CScopedGameStateLock`, with parallel parts on the "Primary Task" threads. The main
  thread waited in `CScopedGameStateLock` (from `CIngameInterfaceIdlerGfx::UpdateWithGameState` +120) in 79 of
  517 samples. The mod's tick runs from the main dispatch queue inside `CSdlEvents::HandlePdxEventsNormal`
  (`CApplication::UpdateOneFrame` +104), outside the lock. Paused, the session thread only sleeps.
- What it means for the mod: its tick runs on the main thread BETWEEN frames, outside that lock. Widgets are the
  main thread's own and are read there. Anything read straight from the simulation (the map, and every list the
  game does not build as widgets) takes a `CScopedGameStateLock` of the mod's own around the read, held as briefly
  as possible since it is exclusive (LIVE from the main thread: the next section; the mod's is `game::text::Locked`,
  `src/game/text.h`).

## The map: provinces, titles, geography (read statically 2026-11-19; the probe `map` LIVE 2026-11-19, Mac, paused)

- The map exists as data twice. On disk, `game/map_data`: `definition.csv` (14,308 rows: id, colour, a name key),
  `adjacencies.csv` (about 400 straits and other crossings), `default.map` (sea zones, impassable, lakes),
  `positions.txt`, `provinces.png`, `geographical_regions/`. In the game: 13,475 province slots (ids 1..13,474).
- Reaching it (the offsets are in `probes/map.cpp` with the function each was read from): `_g_CurrentGameState`
  (CGameState*) -> `GetProvinceManager` -> `GetProvince(id)`; `CJominiMap::_pJominiMap` +0x258 holds each
  province's map template by id, the same object as `CProvince`+0x18 (and +0x8). A template's adjacency array
  gives every neighbour's id, land and sea alike (Thomond 45: Ennis, Aonach Urmhumhan, Desmond, Galway Bay,
  Kincora, Kilmallock). An entry's +0 is its `EAdjacencyType` (`AdjacencyToString`'s table: 0 normal, 1 strait,
  2 river, 3 river_large, 4 impassable), +8 the province crossed (`SetAdjacency`, read whole). LIVE: Thomond to
  Ennis is 2 (a river border); Middle Seaxe (1527, London) to Suthweorc is 3 through River Thames 629.
- Kinds of province: sea zones, major rivers (`river_provinces`, navigable water), lakes, impassable seas and
  wastelands (`impassable_mountains`, e.g. Eastern Sahara 730) are all provinces with neighbour lists; the 834
  rows of `definition.csv` that start with `#` are unused, which is the whole difference from 14,308. A template's
  bytes (static: the `is_*` triggers' `GetEvaluated`; ALL LIVE-CONSISTENT on six provinces): +0x18 coastal (on a
  sea zone: touches land), +0x19 lake, +0x1a island, +0x1b land (wastelands too), +0x1c impassable, +0x1d sea,
  +0x1e river province, +0x1f riverside, +0x20 lakeside; +0x40 the port's sea zone (0 none). Some wastelands have
  no localized name (LIVE: "LIBYAN DESERT", "WESTERN_DESERT" come back as keys) and no terrain.
- Mechanics (static, from game files and named functions; not seen live): a province's shape matters only through
  its adjacency (computed from `provinces.png`; a land border becomes a river border where the line between the
  two centres crosses `rivers.png`) and its centre pixel (template +8: `CProvince::CalculateDistanceTo` is the
  distance between centres, read whole). The heightmap is graphics only. Terrain is assigned per id in
  `common/province_terrain` (movement, defender advantage, combat width, supply). Sizes (pixels counted in
  `provinces.png`): land provinces with holdings median 985 (about 31 x 31; smallest 121), sea zones median 13,778
  (about 117 x 117), river provinces about 20 x 20, lakes about 26 x 26, wastelands from 4 to 2.4 million. River, large-river and strait
  borders give the defender +10, +20, +30 (`CProvince::AddTerrainCombatEffects` with the adjacency type). Winter
  severity is per province. Geographical regions (630, 253 with names) are used by script.
- Roads (static, not seen live): a road (`CRoad`, from `common/roads`: 2,060 land and 2,141 sea) is a route of
  provinces between two trade markets, tier 0 to 5 (0 not drawn), growing with the trade routes on it.
  `CProvince`+0xa90 is the province's road ids (+0xa9c count), +0xaa8 its highest land road; a road's +0x18 is its
  provinces in order, +0x68 its tier; `CRoad::GetName` is "From to To" (`ROAD_NAME`). The highest tier gives the
  province and armies its bonuses. Bridges are not gameplay: `gfx/map/map_object_data/bridges.txt` places
  meshes, and a river crossing's effect is the adjacency type alone. DLC: `CRoadManager::GenerateAllRoads` has no DLC
  check, so the 125 tier-1 "historical roads" exist in every game; tiers grow only from trade routes, whose
  creation is Silk and Silver content in script (`has_gdp_dlc_trigger`); not tested without the DLC.

- LIVE: `CProvince::GetNameNoTooltip` (CString through x8) gives the county's name for a county's capital
  province and the barony's otherwise, in the culture's own spelling (Corcaigh, Luimneach); a sea zone's name
  ("Galway Bay"). `CTerrainType::GetNameNoTooltip` gives the terrain ("Wetlands", "Plains", "Coastal Sea").
  `CProvince`+0x998 is the barony's title ref; following each title's de jure liege (+0x148) gives the chain
  b_limerick Luimneach, c_thomond Thomond, d_munster Munster, k_ireland Ireland, e_britannia Britannia (tiers 1-5),
  each named by `CLandedTitle::GetName(0)`.
- Moving on the map the game's own way (named here; `SelectProvince` and `PanCameraToProvince` were called LIVE
  the same day, next section): `CIngameInterfaceHandler::SelectProvince`, `PanCameraToProvince`,
  `SetHighlightedProvince`, `GetMapModeProvinceSelection` (what a click selects in the map mode;
  `GetBestNeighbourSelection` is its fallback for water and the like, not a gamepad cursor),
  `CSelection::GetSelectedProvinceId`. The probe read the simulation outside the lock with the game paused; the
  mod must not (the section above).

## The map, driven live (2026-11-19, Mac; probes `cam`, `prov`, `units`; three research agents' static readings)

- The game-state lock from the main thread: `CScopedGameStateLock` C1 `(EGameStateAccess 1, label)` on a 0x48-byte
  buffer, D1 to release (both read whole). LIVE: taken in 0-1 us paused; with the game running, 11 of 12 takes were
  immediate and one waited 1.4 ms for a day's tick. Every read below ran under it.
- The game's text engine works from the mod (LIVE): `PdxDataLocalizeEx<char const(&)[9], CProvince const*&>`
  (static: x0 a `CPdxStringView` {char*, int length, byte 0}, x1 null, x2 the scope's name, x3 a pointer to the
  object pointer; a CString through x8; read whole) and its `CCharacter` twin (scope `CHARACTER`) evaluate the
  .gui language: `[PROVINCE.GetCounty.GetTitle.GetHolder.GetUINameNoTooltip]` gave "King Harold II Godwineson of
  England", `...GetHolder.GetPrimaryTitle.GetNameNoTooltip` "Kingdom of England", `GetCounty.GetCulture` and
  `GetFaith` "Anglo-Saxon", "Catholicism". A wrong function name gives an empty string. The text carries the
  game's markup (`high`, `TOOLTIP:NICKNAME,...`). Script content answers too (LIVE): custom localization
  (`[PROVINCE.Custom('TerrainTypeProvince')]` "wetlands", `[GetPlayer.Custom('GetMyMovement')]` "Other Rulers"),
  script values (`[GetPlayer.MakeScope.ScriptValue('adulthood_start_age')]` 16) and variables
  (`[GetGlobalVariable('start_epidemic_grace').IsSet]` 1, set by the game-start script); global promotes such as
  `GetPlayer` need no scope object. Cost (probe `bench`): 0.5 us per expression, 12-14 us per hover tooltip; a
  direct read of every province's culture 0.14 ms and the contiguous culture clusters (346, of 213 cultures)
  0.8 ms. `PanCameraToProvince(prov, false)` LIVE moved the camera smoothly to Dublin (623, 3462), zoom unchanged.
- The hover tooltip for any province (LIVE): `NProvinceInterface::GetProvinceTooltip(CProvince const&, bool, bool,
  bool)` (static, two CStrings through x8: text and click hint; the hover passes false, mode==1, mode!=1) gave
  "Barony of Luimneach / Wetlands / County Holder: You / Prosperity: 6" and "Click to select"; a wasteland gives
  "Impassable terrain". It includes the current map mode's own `barony_description`. The current `CMapMode*` is
  handler+0x6d8 (its key at +0x10: "realms").
- The handler: `AccessCurrentIngameInterfaceHandler()` (static, read whole; null outside a game).
  `SelectProvince(int)` (member; calls `CSelection::Clear`, `AddProvince`, then `HandleProvinceSelection`, which
  reads the keyboard's Ctrl (slot +0x28, `IsControlDown`) for Ctrl-explore; static 2026-11-21) LIVE opened `holding_view` for Thomond, the same as a click.
- The camera: handler+0x6c8 `CJominiCamera*`: +0x710 focus (x, y, z; x and z are map pixels), +0x71c zoom,
  +0x744 zoom step, +0x7b0/+0x7bc the 35 step distances (70 to 6500). `ZoomToStep(int)` (member, read whole)
  LIVE: step 34 is the paper map (the panel "Paper Map, Selecting: Realms", NO map icons at all), step 0 the
  details map ("Selecting: Holdings"; name banners add tax and levies). `PanCameraToProvince(CProvince const&,
  bool)` is the agent's reading, called LIVE above (Dublin). Pushed Page Up/Down keys do nothing with the game in the
  background.
- The province at a map point (LIVE): `CJominiMap::_pJominiMap` +0x1f8 (CMapGenerator) +0x20 is a `uint16_t` id per
  pixel, +0x50 width 9216, +0x54 height 4608; memory row = 4607 - the png's row (the camera's focus (473, 3412) is
  Thomond, 45). Loaded once; no lock needed.
- Map icons are `CPdxGuiWidget`s under `layer_window/{bottom,middle,top}_layer`, built only for provinces in the
  camera's frustum (`CJominiMap::FindProvincesInFrustum`); each icon's data context is its icon object
  (`CProvinceMapIcon`, its province at +0x120).
- Units (LIVE, `units`): `TPdxRef<CUnit>::_pDatabase` (slots of 16 bytes, object at +8; 'Unit' at +0x14); CUnit +0x18
  kind (0 army, 1 fleet), +0x20 its CProvince*, +0x38/+0x44 its path (the last entry's first int the destination),
  +0x174 owner ref. 19 armies on 22 September 1066, 11 moving: William of Normandy's from Lisieux to the English
  Channel and Bayeux to Wight, Haraldr IV's from Trondheim to Bernicia; no fleets until an army embarks.
  Characters: `TPdxRef<CCharacter>::_pDatabase`, id at +0x18, 'Char' at +0x1c.
- Static only (agents): de facto offsets (CProvince+0x99c occupant, +0x9b0 its units, +0x9c8 combats, +0x9f8
  siege; CLandedTitle+0x168 holder, +0x128 de facto liege), sieges, combats, raids and travel plans, the 85 map
  modes (`gfx/map/map_modes/map_modes.txt`; selection and colour enums), the colours computed in code from the
  same getters a mod can call, and the holding view's contents. The text engine reaches most of it by name.

## The map for the two navigation designs (read statically 2026-11-19 by two research agents; mostly LIVE the same day, probe `geo`)

- County neighbours are stored (`CCountyManager::SetupCountyNeighbours`, at setup): `CCountyData` +0x40 neighbouring
  counties (`CCountyData*`, count +0x4c), +0x60 bordering provinces outside the county (+0x6c), +0x78 bordering water
  (+0x84); +0x18 the county title ref, +0x20 the capital `CProvince*`; tag 'CoDa' at +0x3f8. Straits count; a sea
  zone, wasteland or river province between two counties does not. Higher tiers are computed on demand
  (`CTitleNeighboringRankTitleListBuilder`: the title's de jure counties, their neighbours, up `GetDeJureLiegeOfTier`;
  excludes the title's own counties, so never the title itself: `GetNeighborCountiesInclAcrossWater` takes the set difference; read whole 2026-11-21); the `_and_across_water_` lists allow up to 2 water provinces
  (`ACROSS_WATER_PROVINCE_MAX_DISTANCE`). No text-engine function lists neighbouring titles.
- Trees: `CLandedTitle` +0x150 de jure vassal refs (count +0x15c; [0] the capital vassal), +0x130 de facto vassal
  refs (+0x13c), +0x128 de facto liege. Ruler: `CCharacter`+0x1a8 landed data: +0x1f8 held title refs (+0x204; [0]
  the primary), +0x230 vassal contract refs (+0x23c; `TPdxRef<CSubjectContract>`, a contract's +0x20 the subject),
  +0x260 tributaries. `GetLandedTitleManager` = [gs+0x88]+0x7000; `AccessLandedTitlesOfTier(t)` = mgr+0x40+t*0x18
  (a ref array, count +0xc). The text engine can count data models (`GetDataModelSize`) but not step through them:
  walk with direct reads, name with `PdxDataLocalizeEx<char const(&)[6], CLandedTitle const*&>` (scope TITLE; not
  yet read whole).
- Geographical regions (`CGeographicalRegion`): +0x10 key (also the localization key, e.g. `sea_irish_sea` "the
  Irish Sea"), +0xd8 province ids (+0xe4). A province template's +0xb8 lists its regions (+0xc4). 28 nested `sea_*`
  regions cover 264 of the 477 sea zones.
- Locations: `CLandedTitle::GetDejureCenter()` returns a CPixel through x8 (a county's capital centre; above, the
  mean of its de jure vassals' centres). `ReAlignPixels` writes a province's pixel mean to template +8 and +0x10.
- Fog of war (always on, no game rule): `CFogOfWarGraphics` (`CApplication::AccessInstancePtr()`+0x870 the
  `CMapGraphics`, its +0x290) +0x98 a byte per county index (`CProvince`+0xaf4): 1 the player's top liege's realm
  and war allies', 2 their neighbours, 4 counties with the player's (and liege chain's, visible vassals') armies,
  8 their neighbours; `IsCountyVisible(idx, 0xff)`. Swapped in on the main thread; no lock. It hides army, raid and
  combat icons, unit models and movement arrows; the province tooltip and the text engine do NOT check it, and
  `CProvince`+0x9b0 lists every unit, so the mod must filter armies by it itself.
  What else checks it (callers of `IsCountyVisible`, read statically on 1.21.0.3): `CProvinceMapIcon::ShouldHave`
  (the siege and raid icons: none in fog), `NMapIcon::ShouldHaveMapIcon` (unit icons), `CalcArrowLengthType` (no
  arrow for a unit in fog), `CCombatPredictionMapIcon::CollectArmiesInProvinceBetweentArrivalAndDeparture` (the
  battle prediction leaves hidden armies out), `GetCharacterLocationDescription` and `OnGoToCharacter` (a commander
  whose army is in fog is not described as "Commanding army in ..."; the text falls through to their court), and
  `CGameAudio::UpdateMapParameters` (the map's ambient sound, through `GetCountyAlpha`). The AI keeps its own fog
  through `NWar::IsCountyInFogOfWar` (`SAICountyInfo::CalcOrGetFogOfWarStatus`). The province tooltip lists no units
  at all (`GetProvinceTooltip` read: occupation, holder, prosperity, terrain, winter, raid information only), but its
  occupation line (`PROVINCE_TOOLTIP_OCCUPIED`) is not fogged: an occupied county shows who holds it wherever it is.
  No fog-independent sign of a hidden army was found in the map's code. The outliner has one (`hud_outliner.gui`,
  read statically): pinned holdings reuse `outliner_holdings_info`, whose row shows a raid icon
  (`Holding.GetProvince.HasActiveRaid`, tooltip `MAP_RAID_TOOLTIP`) and a siege icon (`HasSiege`, tooltip
  `GetSiege.GetSiegeDescription`) with no fog condition, so a holding pinned anywhere reports a siege or raid in
  fog, and so a hostile army there. The outliner's army list is the player's own; a pinned character shows
  only at-war and military strength, not where their armies are. Not seen live.
- Rivers stay in memory: `_pJominiMap`+0x1d8 `SRiverImageData` (+0 height 4608, +4 width 9216, +8 the bytes):
  0 source, 1 tributary joins, 2 split, 3-11 river (narrow to wide), 254 water, 255 land; row orientation unchecked.
- Keys: map modes, speed, pause and go-to-capital are `.gui` `shortcut =` lines (map-mode buttons call
  `SetMapMode('key')`); zoom is an application shortcut (`OnZoomIn/OutFromShortcut`, `ZoomToStep`); camera panning
  polls `SDL_GetKeyboardState` (arrows and W A S D), so pushed keys can never pan. Shortcuts without Ctrl/Alt are
  blocked while SDL text input is active (`NGuiContext::AllowShortcuts`).
- Map modes: database `CAbstractGameDatabase<CMapModeDatabase>::_pInstance` +0x88 (`CMapMode*`, count +0x94; 85);
  `(anonymous)::GetMapMode(CString const&)` by key; the name is the key localized. `CIngameInterfaceHandler::
  SetMapMode` queues a recolour that asserts `CMapGraphics`+0x2a10 (`_CanQueueMapChange`, true only inside the
  interface's frame update): from the mod's tick use the game's shortcut (`pass_to_game`) or the button, not a
  direct call, until checked live.
- Camera: `SetCameraPosition(CVector3)` jumps (zoom unchanged), `SetCameraPosition(CVector2, step)` jumps with a
  zoom step; map icons are rebuilt for the frustum each frame (`CMapIconLayer::CacheCamera`).

- LIVE (probe `geo`, game paused, 2026-11-19): Thomond's county neighbours are Ennis, Desmond, Athlone, Ormond and
  Ossory, bordering water Galway Bay; the de jure chain with `GetDejureCenter` (the barony and county at the
  province's centre (473, 3412), the duchy at (484, 3404), Ireland (556, 3466), Britannia (741, 3459)); the duchy's
  four de jure children; the de facto chain (+0x128) stopping at the independent Petty Kingdom of Munster, whose
  +0x130 lists its counties; the holder's six held titles (+0x1f8) with 1 vassal contract and 3 tributaries. A
  county's de facto vassal list holds its baronies too. The TITLE text-engine twin names titles ("Earldom of
  Thomond"). NOT confirmed: `AccessLandedTitlesOfTier` at mgr+0x40+t*0x18 gave implausible counts (683 counties).
- LIVE: region lists per province (template +0xb8, pointers to `CGeographicalRegion`, key at +0x10): Thomond is in
  26 (world_europe_west_britannia, world_europe, custom_ireland, hunt and material regions...); Irish Sea and
  Galway Bay are in sea_irish_sea < sea_north_atlantic < sea_atlantic_ocean.
- LIVE fog: 5,533 county levels; with the player's three counties only 10 are visible (3 at level 3, 7 at level 2);
  ALL 19 armies on the map were in fog. Index `CProvince`+0xaf4.
- LIVE rivers: the image is flipped like the province image: png row 1151 columns 529-530 (values 4, 5) are at
  memory row 3456; no river line at London's centre (the Thames there is a water province).
- LIVE map modes: the database lists 85 (keys only; many are interaction or debug modes). A pushed T (cultures) did
  NOT switch the mode with the game in the background; clicking the button (`probe click
  @map_mode_cultures_button`, the unnamed push button inside) did, and the province tooltip then led with the
  mode's line ("County Culture: Irish, Top Liege's Culture: Irish"). Pushed keys seem not to reach the game's
  shortcuts while it is in the background (Page Up the same).

## The map browser's facts (2026-11-21, Mac; static by five research agents, LIVE where marked, probe `mapview`)

The agents' full notes (every function with its address) were in the session's scratchpad; what the mod needs is
here. Offsets are 1.21.0.3's.

- **Which pick is running** (static): `CIngameInterfaceHandler`+0x58, the GUI mode, written only by the virtual
  `SetGUIMode`. 3 the plain map (LIVE, also with an army selected and its window open), 1 pick a character, 4/5
  place/move a rally point, 6 grant titles, 7 revoke title, 8 declare war, 9 war overview, 0xa council task
  location, 0xb/0xc grant/retract vassal, 0xd lease out baronies, 0xe the title selector (decisions' "pick a title
  of tier"), 0xf men-at-arms origin, 0x10 activity planner, 0x11 travel, 0x12 move domicile, 0x13 title troops,
  0x14 migration, 0x15 raise troops at a location, 0x16 great project, 0x17 trade route. Each pick window's
  Hide/Close sets 3 again. `GuiModeAllowsLeftClick` is false in 8 and 0xd. Views: `[handler+0x90+idx*8]`, shown =
  vtable +0x50 (pick views: 0x65 activity planner, 0x6e travel planner, 0x70 travel route edit, 0xad title
  selector, 0x8f move domicile, 0x92 migration, 0x9a raise troops, 0x0b interaction confirmation...).
- **A click cannot be faked** (static): `OnLeftMouseUp`/`OnRightMouseUp` take the province from handler+0x704,
  rewritten each frame from the real mouse (`GetProvinceIDFromMouse`), and a right click must release over the
  province it pressed. So each pick is made by calling what the click calls, under `CScopedGameStateLock(1)`
  (the game runs them inside `UpdateWithGameState`'s read lock; the lock nests): grant/revoke
  `SelectTitle(barony)` (toggles: twice deselects), title selector `SetSelectedTitle` (checks nothing: test the
  window's list +0xf0/+0xfc first), activity `CanSelectDestination(prov, CString* reason)` then
  `SelectDestination`, travel `CTravelRouteEditWindow::SelectProvince` (reads the real Shift), move domicile
  `SetDestination` (NOT a pick: for some domiciles it posts the move at once; only on confirm), migration
  `SetTarget`, transfer vassal `SelectVassalFromProvince`. None reads the mouse or the hovered item.
- **Grant Titles, LIVE** (courtier Lorcán, from his interactions): GUI mode 6, map mode `grant_titles`; the
  window at handler+0x108 (view 0xf). `CGrantTitlesInteractionWindow::GetProvinceTooltip(prov)` (member, through
  x8) gave the map's reason per province: Thomond "Your Domain, You cannot grant your Realm Capital", Ennis and
  Kincora "You can grant Earldom of Ennis, Click to add to grant selection", Desmond (not the player's) nothing.
  `SelectTitle(barony of Inis)` selected the Earldom of Ennis in the window's list (the domain size and effects
  followed). A second call, with the barony or with the county, did NOT deselect it (not explained: the window's
  own list button is the way back). Escape closed the window and the interaction menu; the mode went back to 3
  and the map mode to realms.
- **Grant Titles and Revoke Title on the map** (read whole 2026-11-21, LIVE): `OnLeftMouseUp` in GUI mode 6 or 7
  calls the view's (`[handler+0x108]` / `[+0x110]`) `SelectTitle` with the clicked province's barony.
  `SelectTitleForConfirmationWindow` finds the list item of that title, else of its de jure liege (the county),
  in the confirmation window's list (+0xf58; items by value at +0xf60, count +0xf6c, 0x40 bytes, title id +0x24,
  selected byte +0x28), and only if `IsSelectable` toggles it through `LandedTitleSelect`: a selected title is not
  selectable, so a map click never deselects (LIVE, both windows); the list button's `OnClick` toggles without
  asking. `GetProvinceTooltip` (CString through x8) is `BuildProvinceTooltip`: the realm and domain lines, the de
  jure title, then per title of the list "You can grant X" (`GRANT_TITLE_PROVINCE_TITLE_TOOLTIP`), "You are granting
  X" (`..._SELECTED_...`), each with a `#I` click hint, or "Can only grant titles from your own domain". Revoke
  Title needs Limited Crown Authority (`add_realm_law_skip_effects = crown_authority_1` by console) and selects
  the only title itself (`SelectAvailableTitleIfOnlyOne`).
- **The player's capital**: `[GetPlayer.GetCapitalLocation.GetNameNoTooltip]` gave Thomond (LIVE);
  `CCharacter::GetCapitalLocationId()` (member, read whole: the realm capital title's province id, 0 for none).
  The Activities window was "Not available" from the hub in this save, so the activity planner was not driven that
  day (it was on 2026-12-21: "The top bar's windows without keys", below); a
  new travel plan is started by script (activities, decisions), the planner only edits one.
- **World regions for the geography tree** (static by an agent, the list LIVE, probe `mapview regions`): the
  database `CAbstractGameDatabase<CGeographicalRegionDatabase>::_pInstance` +0x88 (+0x94 count; 754 LIVE); a
  region's +0x10 key, +0x28 tag. The `regions =` and `duchies =` lists are NOT kept (`PostSetup` expands them to
  province ids at +0xd8 and frees the keys), so the nesting is rebuilt from county-set containment among the
  `world_*` regions (leaving out `innovation`, `horse_buildings`, `earthquake` and the overlapping thematic ones:
  Persian Empire, Persia, Atlantic, Himalaya, the two eastern steppes; offline this gave 8 roots covering all
  3,549 landed counties, each node exactly split by its children). Per region,
  `CCountyManager::GetGeographicalRegionCache(region)` (member on [gs+0x88]+0x14c10, returns a pointer; built at
  setup or load, fixed in play): +0 sorted county indices (+0xc), +0x18 the bordering counties outside it (+0x24),
  +0x50 sorted county title ids, +0x68 the box of province centres (LIVE: Britannia 93 counties, 1 bordering,
  (437,3215)-(1042,3855); Western Europe 519; Africa 451). Neighbouring regions: none stored; B borders A when A's
  bordering counties meet B's counties (`IsAdjacentOrOverlapping` ignores its argument: do not use).
  `GetNameNoTooltip()` (member, CString through x8) LIVE: "Britannia", "Western Europe", "the Sahara", "East Asia";
  five regions have no name and come back as their key (`world_africa_north_west`...): treat name == key as none.
  A leaf's duchies: each county's de jure liege (+0x148). The camera's `PanCameraToRegion` frames the box's centre
  at the flat map's step.
- **What a plain click opens** (static): `GetMapModeSelectionMode` is 0x10 holding when the map mode selects holdings
  close up and the camera step is below `SELECT_CHARACTERS_ZOOM_STEP` (9), else the map mode's selection (3 barony,
  4 county ... 8 hegemony, 1 realm character, faith, culture, house...); `HandleMapSelectedGUI` opens the holding
  view, character window, title view and so on.
- **The army order** (LIVE, paused, probe `mapview order:46`: the 1st Army of Thomond took the order and its arrow
  showed toward Inis): per selected unit (selection: handler+0x738 -> +0x58 items of 12 bytes, count +0x64; type 0 a
  unit, id at +4), skip `IsControlledByCompanionAI`; `CMoveUnitCommand::CalculateUnitOrderType(unit, prov,
  !Shift)` (static; 0 new, 1 append, 2 none: skip); `CUnit::CanGetMoveOrder(type)`; `CMoveUnitCommand` C1 on a
  0x168-byte buffer (1, unit id, province id, type, pathfind 2, gathering = !Ctrl);
  `NSession::PostCommand<CMoveUnitCommand>(cmd, 0xe, null)` (clones it); D1. The game also plays
  `CGameAudio::PlayGameAudioEvent` 3 (army) or 4 (embarked) per unit (not yet done by the probe). The post is the
  session's synchronized command, sent in multiplayer as a click's is.
- **The movement readout** (LIVE): `SSelectedMovementInfo` at handler+0x16a60; `CalcForProvince(prov)` (member;
  reads the real Shift for the append preview; writes only the struct and a static path result) then
  `BuildMovementTooltip()` (two CStrings through x8; the second is always empty here, the click hints are in the first), then `CalcForProvince(the hovered province)` to put
  it back. With the army in Luimneach: Inis "Right-click to march here, Predicted arrival: 11 days (1 Feb)" with
  advantage and supply; Galway Bay "30 days ... Will pay Embarking Fees"; an impassable wasteland "Impassable
  terrain, This Barony has impassable terrain". Flags: +0x18 armies, +0x1c with no path, +0x20 embarking, +0x21
  attack at the destination, +0x22 attrition. Only the first army's arrival is given.
- **Travel days per border** (LIVE): each adjacency entry (0x30 bytes, template +0x48, count +0x54) holds at +0x10
  the cost (CFixedPoint int64, 1.0 = 100000) = centre distance in pixels / the mean of the two terrains'
  `movement_speed`, fixed at map load (`ProcessProvinceNeighbour`). `CPathfinder::GetMovementCost`: land to land
  cost / land speed, water to water cost / water speed, land to water `EMBARK_COST`, water to land
  `DISEMBARK_COST`. The defines (int64 fixed, read live): `NArmy::MOVEMENT_SPEED` 3, `NFleet::FLEET_SPEED` 15,
  `NPathFinding::EMBARK_COST` 30, `DISEMBARK_COST` 10, `MOVEMENT_SPEED_RETREAT` 4.5. Thomond 45: Ennis 46 cost 41.4
  (13.8 days at 100%), Aonach Urmhumhan 57.3 (19.1), Desmond 65.7, Kincora 60 (20), Kilmallock 34.3, Galway Bay 30
  days. A real army's speed: `CUnit::GetLandSpeed` (3 x (1 + modifiers + 0.2 in friendly land ...)) and
  `GetWaterSpeed`, at its current province. Character travel uses the same costs at 5 a day on land, 7 at sea,
  boarding 15 and landing 5 on top. The game's day formatter is `GetGameTimeDifferenceForDiffDays`.
- **Title tooltip** (LIVE): `NLandedTitle::GetTitleDejureTooltip(CLandedTitle const*)` (static, one CString through
  x8, read whole) for every tier: name, "De Jure part of", "Your Title, Holder", the border wars policy, the line of
  succession, "Not created" for an empty empire, click hints; markup to clean. It posts a
  `CRecalculateSuccessionCommand` for the holder each time it is built (synchronized, as each hover does): once per
  keypress, never per frame.
- **Tiers and capitals** (static): 6 is hegemony (`GetTierFromName`); only `h_china` has land (five landed empires);
  no land duchy or kingdom lacks a liege in the files, but drift can make one, so +0x148 is read live. Titular
  (no land): +0x15c == 0, `CalcIsTitular` recursive. A county's capital barony is de jure vassal [0]
  (`MakeCapitalBarony` keeps it there); above the county the capital is +0x124 `GetPreferredCapitalCounty` (LIVE:
  Ireland's Dubhlinn, Britannia's Middle Seaxe), and [0] is not it in 74 titles. No sea zone, river, lake or
  wasteland has a barony. `GetSpecialProvinceTypeTooltip`: "Impassable terrain", "Mare Incognitum", "Lake",
  "<name> Major River". Sea regions: three tops (Atlantic, Indian Ocean, inland steppe seas), uneven depth; the 213
  sea zones of East and Southeast Asia are in none.
- **Framing a title** (LIVE): `PanCameraToTitle(title, true)` (member) frames the de jure area's county capitals and
  picks a step by extent (`TITLE_ZOOM_LEVEL_EXTENTS`, `TITLE_ZOOM_LEVEL_BY_EXTENT`); false only zooms out. Luimneach
  and Thomond 4, Munster 5, Ireland 7, Britannia 13 (files: kingdoms 4 to 20, empires 11 to 20). Steps 0 to 34 are
  distances 70 to 6500; 21 on is the flat map, 34 the paper map on a table (no icons).

## The map's audio and the camera (2026-11-21, Mac; static by a research agent, LIVE where marked, probes `mapaudio`, `cam`)

- Three layers (static): (1) one 2D nature bed, `event:/SFX/Ambience/2D/Nature/masterAmbienceSystem`, mixed by
  nine global parameters (Desert, Field, Forest, Hills, Mountain, Ocean, River, Steppe, Taiga) from what is ON
  SCREEN: 80 screen points (`sound/map/ambience/sensor_patterns.txt`) cast into the terrain about five times a
  second, only after the camera moved (`CSensorRaycastSystem::Update`), nearer points counting more; plains,
  farmlands, wetlands, floodplains and drylands all give Field, oasis River, impassable nothing. (2) 3D emitters on
  holdings (city, castle, temple per culture or faith family; sieges, epidemics, winter, units, battles): at most
  30, the nearest to the listener that were drawn last frame and are inside their own maximum distance
  (`CHoldingGraphicsManager::CalculateWantedAudioInstances`), each coloured by its own province (terrain, fog,
  siege, combat, season, disease, settlement size: `CGameAudio::UpdateMapParameters`). (3) `CameraHeight` and
  `MapHeight`. Music does not follow the camera. The nature emitters in `audio_emitters.txt` are commented out.
- The listener (static, `CJominiEars::UpdateFromJominiCamera`): above the look-at point at height 10 + 1990 x
  (distance - 70) / 6430: step 0 10, 4 42, 5 53, 6 66, 7 80, 9 111, 12 166, 20 370, 34 2000.
- LIVE (muted; FMOD still computes): every holding event (western, nordic and MENA castles; western, tribal and sea
  cities; church, mosque and pagan temples) has min 8, max 80; the siege ambience max 100, `combat_ambience` 150,
  winter 20 to 80. So holdings are heard only below step 7 (within about 79 map pixels of the centre at step 0, 68
  at step 4, 59 at step 5, 46 at step 6; a land province is about 31 wide), sieges to about step 8, battles to
  about step 11; above that only the nature bed.
- LIVE: the bed's values are normalized so the strongest terrain is 1.0 (`getParameterByName`'s final value). Over
  Thomond: Field leads at steps 0 to 4, Ocean from step 6 as the coast comes into view. Over Ravensburg: Field 1,
  Hills 0.6 at step 0, Mountain 0.5 from step 4 (the Alps on screen). Over Saraychiq (the steppe): Desert and Steppe
  1 at step 0. Over the Eastern Sahara wasteland at steps 0 to 8 the values did not change from the previous place:
  an impassable province adds nothing, so a wasteland filling the screen keeps the last mix. `MapHeight` 54 at step
  0, 154 at 4, 327 at 8, 510 (its cap) from 12; `CameraHeight` keeps rising. The paper map (step 30) still gave a
  mix (Ocean 1 over Ireland); the terrain layers are silent there all the same (below).
- LIVE, what plays by zoom (probe `mapaudio playing` and `bed`: every event with live instances, and the
  audibility of the bed's channel groups; over Thomond, paused, muted): at step 0 four western castles, two western
  cities, a church, two heavy-winter emitters, the bed and the music; at step 12 a gathering army, the bed, the
  music; from step 20 to 34 only the bed and the music. Inside the bed (parameters: the nine terrains,
  CameraHeight, MapTableRoom, disease_global) the nine terrain groups are fully audible at step 0, 0.17 at step 12
  and silent from 20; a wind group (samples `amb_wind_very_light`, `medium`, `heavy`, `wind gust`) is 0.03 at step 0,
  0.12 at 12, 0.15 at 20, 0.13 at 21, 0.02 at 25 and silent at 34; a room group is silent to step 12 and rises
  from 0.02 at 21 to 0.59 at 25 and 1.0 at 34: the map table's room tone (samples `room_loop`, `maproom_asian_loop`,
  chosen by `MapTableRoom`, the player's map-table style). So the paper map plays the room around the table and
  the music, no land. The terrain samples (`MasterAmbientSystem.bank`): field base, forest base with crows, tree
  falls and rustling leaves, desert base with sand and debris, steppe bed and gusts, strong waves and seagulls, a
  river hydrophone.
- LIVE: the camera's glide (`PanCameraToProvince`) eases in: Ireland to Constantinople (about 2,200 pixels) in
  about a second, a neighbour in a fraction of that. Some wastelands are named by key: "ALPS 6", "ALPS 5".

## The map's tree for the title-tree view (read whole 2026-11-21 for `src/game/map.cpp`; LIVE the same day, Mac, the walk save)

What the mod now reads and calls for the hub's Map stop; the offsets are in `src/mac/game_binding.cpp` with the
function each was read from.

- Provinces: `CGameState::GetProvinceManager` is `[gs+0x88]+0x4118`; `CProvinceManager::GetProvince(int)` reads the
  array at +0x28 for ids 1 to the count at +0x34 less one (the null province otherwise). A province is checked by its
  tag 'Prov' at +0xafc (as `PanCameraToProvince` checks it); its template at +8; the template's centre at +0x10 (two
  ints: what `PanCameraToProvince` pans to and `ProcessProvinceNeighbour` measures from); its barony's id at +0x998
  (`CProvince::SetTitleOneWay`); its id at +0x10 (the `CJominiProvince` at +8, `GetProvinceId` reads its +8).
- A template's kinds (`NProvince::GetSpecialProvinceTypeTooltip`, read whole): +0x1c impassable (with +0x1d set an
  impassable sea, "Mare Incognitum"), +0x19 a lake, +0x1e a major river, +0x1d a sea zone. Its adjacencies
  (`CJominiProvinceTemplate::IsMoveAdjacent`): +0x48, count +0x54, 0x30 bytes each, the type at +0 (4 impassable:
  not a move), the neighbour's id at +4; the cost at +0x10 (`ProcessProvinceNeighbour`).
- Titles: looked up in `TPdxRef<CLandedTitle>::_pDatabase`, laid out as the characters' (entries +0x20, count +0x2c,
  16 bytes, the object at +8; `GetDeJureLiegeOfTier`); a title's id +0x10 and tag 'Land' +0x14, its tier at
  `[+0x50]+0x5c` (`GetTier`), de jure liege +0x148, de jure vassals +0x150 (u32 ids, count +0x15c), preferred
  capital county +0x124, and a barony's `CProvince*` at +0x390 (`CLandedTitle::GetProvince`, which follows a county's
  first vassal down to it).
- The player: `(anonymous namespace)::GetLocalPlayer()` (datafactoryhooks.cpp, the text engine's `GetPlayer`):
  static, the local player's `CCharacter*` or the null character. `CCharacter::GetCapitalLocationId`: member, the
  realm capital's province id. LIVE: Luimneach (Thomond's capital barony).
- The camera: `CIngameInterfaceHandler::PanCameraTo(CPixel, int step, bool force)` (member; the pixel by pointer)
  sets the camera's target (it glides) and zooms to the step (not forced: only to zoom out); `PanCameraToTitle`
  frames the title's de jure area with the game's step for its extent; `CJominiCamera::ZoomToStep` writes the step
  at +0x744 at once (so it can be read straight after). LIVE: the barony at step 0, the county 4, the duchy 6,
  Ireland 9 (the game's 7, raised to the floor), Britannia 15 (the game's 13, raised).
- LIVE, the readings: Luimneach's neighbours Inis (north, 14 days, river), Kincora (north-east, 20, river),
  Aonach Urmhumhan (east, 19), Kilmallock (south-east, 11), Tralee (south-west, 22), Galway Bay (north-west, 30:
  boarding); Galway Bay's are Donegal Bay (8 days), nine coastal baronies (10 days each: landing), Dingle Bay and the
  Atlantic (impassable, "Mare Incognitum"). Ireland's only neighbour of its tier is Scotland, across a strait;
  Britannia's, Scandinavia across a strait. The Duchy of Meath borders "IRISH LAKES", a lake named by its key (no
  localization, like the wastelands "ALPS 6"), three sea zones all called "Irish Sea", and its four neighbouring
  duchies. Britannia's capital child is England (its preferred capital county is Middle Seaxe).
- LIVE, the tooltips: `GetTitleDejureTooltip` ends with the click hints (`COA_TOOLTIP_CLICK_INFO`: a `#I` line "Click
  to view" and, on the next line, `GO_TO_RIGHT_CLICK` "Right-click to go to location"), which the mod leaves out. A
  barony's province tooltip begins with "Barony of Luimneach", its name. `[TITLE.GetNameNoTooltip]` gives "Barony of
  Luimneach", "Earldom of Thomond", "Bishopric of Ros Cré", "City of Tuam" (the holding's kind).
- Regions (read whole 2026-11-21): the database (`CAbstractGameDatabase<CGeographicalRegionDatabase>::_pInstance`)
  holds `CGeographicalRegion*` at +0x88, count +0x94 (`CGeographicalRegionsWindow::UpdateAllRegions`); a region's key
  at +0x10, its tag 'GDbO' at +0x28; after `PostSetup` its province ids (u32) at +0xd8, count +0xe4, and each
  province's template lists the region (`CProvinceTemplate::AddGeographicalRegion`, template +0xb8, count +0xc4).
  Membership by script goes through a hash set of the ids at +0xf0, not this list. `GetNameNoTooltip` localizes the
  key alone. The camera's framing defines `TITLE_ZOOM_LEVEL_EXTENTS` and `_BY_EXTENT` are `CPdxArray<int>`s (data
  +0, count +0xc), extents largest first; `PanCameraToTitle` takes the first extent the area is above, else the
  first step (`SPixelAABB::GetLargestExtent` is the larger side).
- LIVE, the sea regions (nested by the mod from their provinces): Galway Bay's Page Up is "the Irish Sea" (20 zones
  under it, each named by the game: Sea of Hebrides, Firth of Clyde, several "Irish Sea", Celtic Sea, Dingle Bay...),
  then "the Northern Atlantic Ocean", "the Atlantic Ocean", the top. The Irish Sea borders Scotland, England, Wales
  and Ireland (10 days: landing), the North Sea and the English Channel (regions), The Minch (two zones in no region
  under the Atlantic), and two impassable seas ("ATLANTIC TI", named by its key; "Atlantic"). The Kingdom of
  Ireland borders Scotland across a strait and the Irish Sea. The Irish Sea framed at step 13, the Atlantic Ocean
  at 20.
- LIVE, the world regions nested by the mod (`core map_regions` prints the tree), every `world_` region but the
  thematic ones (innovation, horse buildings, earthquake) and world_persian_empire, world_persia, world_atlantic,
  world_himalaya, world_asia_khitan_steppe and world_asia_shiwei_steppe: 8 tops (Asia Minor, Africa, Siberia, Tibet,
  Asia and India, Steppe, Europe, Middle East). SIX come back unnamed (their key): the five the design names and
  `world_asia_north_east_and_korea`. Two overlaps remain: Central Steppe and Central Asia hold the same 392
  provinces (one is the other's only child), and Korea's 139 are in both Northeast Asia and Korea and in Eastern
  Asia. Egypt is held by no single region (it reaches into the Middle East): its region is its capital's.
- LIVE, the geography tree's neighbours: before the mod left them out, a world region's neighbours were mostly
  major-river provinces (River Thames inside Britannia: the regions of land do not hold the rivers); above the
  duchy only sea zones are now seen, as their sea regions. Britannia borders the North Sea, Northern Europe (by
  strait), the English Channel, the Irish Sea and The Minch; Europe borders the Steppe, Asia Minor and Africa
  (straits) and its seas. Framed: Britannia at 15, Western Europe at 25, Europe at 34.
- The army window and the selection (LIVE 2026-11-21): Raise All Armies (the Military window) raises the army and opens
  `middle/army_window` with it selected (GUI mode 3, one selection item of type 0). Escape closes the window AND
  clears the selection: no other screen can see a selected army, so the map is a Tab-stop of the army window. The
  order, given as OnRightMouseUp gives it (binding `Orders`), took paused: "Gathering: 2 days left, Ennis, 11 days
  left (1 Feb 1067)" in the window; with the append option, the path went on to Athenry (27 days, against 24
  straight). The readout (`BuildMovementTooltip`, read whole by a research agent): the province's own tooltip
  (`GetProvinceTooltip(p, true, false, true)`, which the mod cuts off the front), then the army's name, advantage,
  supply, the click hints (`#I` lines, left out), "Predicted arrival: 11 days (1 Feb)" for the first army only.
  `CalcForProvince` runs a path search per selected army and reads the real Shift (the append preview); the game
  runs it every frame for the province under the mouse (+0x704) while anything is selected.
- LIVE: a border's days at the army's own speed (`CUnit::GetLandSpeed`, a CFixedPoint) rounded up match the game's
  forecast: Luimneach to Inis 41.4 / 3.76 = 11 days, to Kincora 15 ("Predicted arrival: 15 days").
- Cost (LIVE): the Map stop's lists asked again every two seconds at the empire (every barony's borders of
  Britannia) made the worst tick 1.3 ms.

## Keyboard shortcuts from a key event (read statically 2026-11-20; the direct call LIVE the same day)

- The chain, every function read whole: `CSdlEvents::HandlePdxEventsNormal` (SDL_PollEvent; a key event becomes a
  `CKeyEvent` from `keysym.sym` and `keysym.mod`; no windowID or focus test) -> `CInputModeHandler::QueueInput` ->
  the current idler -> `CGameInterfaceHandler::QueueInput` (handler +0x20) -> `CIngameInterfaceHandler::HandleInput`
  (`FlushIgnoredInput` drops keys only under a script-set ignore policy, handler +0x16d60) ->
  `CGameInterfaceHandler::HandleInput` (under `MapIconMutex`) -> `PdxGuiHandleInput` -> `CPdxGuiContext::HandleInput`
  -> `CPdxGuiContext::HandleKeyEvent` -> `NGuiContext::AllowShortcuts` -> `CPdxGuiShortcutManager::
  CheckKeyboardShortcuts` (manager = context +0x3b8) -> `CheckShortcuts` (map keyed by key code and modifier bits;
  then the focus branch, the topmost visible widget, then application shortcuts such as pause and zoom).
- NO step tests window focus: `SDL_GetKeyboardFocus`, `SDL_GetModState` and the window flags are never called on
  this path; `CApplication::HandleWindowFocusChanged` is an empty function.
- Where a key down does not fire: (1) `AllowShortcuts` passes Escape, F1 to F12 and anything with Ctrl, Alt or Cmd,
  and every other key only while `SDL_IsTextInputActive()` is false (text input is turned off at start by
  `CSdlEvents::CSdlEvents`, on by `CPdxGuiEditbox::FocusInEvent`, off by its `FocusOutEvent`); (2) a GUI focus
  widget (context +0xe0) gets the key first, from it up to the root, and if it accepts the key no shortcut runs;
  (3) `OnWidgetShortcut` refuses a hidden or disabled widget (flags 0xa) or one outside the top modal window
  (`IsModalAllowed`). Escape is the `close_window` shortcut and passes (1) unconditionally, which is why it can work
  when T and Page Up do not.
- Pause (`OnPauseFromShortcut`) runs once, then waits for `_bIsAllowedToPause`, which only a Space key-up event in
  `CGameInterfaceHandler::HandleInputPostGuiUpdate` sets again.
- The camera (`CJominiCamera::ProcessInputBits`) sets a pan bit on a key-down event (skipped during text input),
  then clears it the same frame unless `CPdxKeyboard::IsKeyDown` (SDL's key state array) says the key is held.
  SDL's own `SDL_SendKeyboardKey(state, scancode)` (local symbol, static C, main thread) sets that array
  (`_SDL_keyboard`+0x20a) and pushes the event through `SDL_PushEvent`, so through the mod's filter.
- LIVE (2026-11-20, the game in the background, in a game, through `keys::give_shortcut`, which calls
  `CheckKeyboardShortcuts` with the context's focus widget, then pushes the key's release past the mod's filter):
  T switched the map to Cultures and E back to Realms; Space unpaused (two days passed) and Space again paused (so
  the pushed release re-armed pause); Page Up zoomed out one step (396 to 453) and Page Down back. Not tried: panning
  through `SDL_SendKeyboardKey`.

## Mods and DLC at start (read statically 2026-11-19; the order and the files LIVE 2026-11-19)

What Paradox's launcher sets up and the game reads; `src/launcher/model.h` writes the same.

- `CDLCManager::Initialize` (clausewitzlib `dlc.cpp`) enumerates `game/dlc/*/*.dlc`, then reads `dlc_load.json` in
  the user folder ("launcher-generated format v0"; size-capped; logged when absent) with the game's JSON parser and
  takes two arrays only, `disabled_dlcs` and `enabled_mods`; then `InitializeMods`. No other file is read for this
  (no `content_load.json`, no playset database: those are the launcher's).
- `disabled_dlcs`: a DLC's descriptor path relative to `game/`, `"dlc/dlc001_preorder/dlc001.dlc"`. LIVE: the one
  listed is not mounted (22 of 23 mounted, `debug.log` "Mounted Data").
- `InitializeMods` (skipped entirely when the Paradox account's UGC permission is off) parses EVERY `mod/*.mod` in
  the user folder (`AddModFromFile`), then gives each enabled one a priority from its index in `enabled_mods`
  (count - index - 1000). `CDLCDescriptor::IsValid`: a name, and a path or an archive.
- **The order: the LAST entry of `enabled_mods` is mounted last and wins a conflict.** LIVE: two local mods
  replacing the same localization file (`CREDITS`); `[A, B]` showed B's text, `[B, A]` A's, and `debug.log`'s
  "Mounted Data" lines follow the list's order. This is Paradox's launcher's "lower in the list wins".
- A Workshop mod is reached through `mod/ugc_<id>.mod` in the user folder: the mod's own descriptor with
  `path="<its folder in steamapps/workshop/content/1158310>"` (absolute, forward slashes) and `remote_file_id`.
  LIVE (2026-11-19, through the launcher, on the Mac and in the Windows VM): Quando Sumus mounted from its
  Workshop folder. On Windows Steam's registry `SteamPath` is lowercase with forward slashes
  (`c:/program files (x86)/steam`); the game mounted that path as written.
- Traps in real Workshop descriptors (the 60 installed here): four carry their author's own `path="C:/Users/...`,
  which must be replaced; one mod (AGOT+) has no `descriptor.mod`, only `AGOT+.mod`; some have no final newline;
  `replace_path` repeats; `supported_version` is written "1.21.*", "1.21.0", "1.*", "1.*.*" or "1.19.0.6".
- `pdx_settings.txt` keeps the language as `"language"={ version=0 value="l_english" }` INSIDE the `"System"={...}`
  block (line 420 of this machine's file), not at the top level.
- With mods on, the main menu's version line says "(Modified)", and a save made with another set of DLC or mods
  turns Continue off.

## The in-game main screen: HUD, messages, console (2026-11-20, Mac; LIVE where marked, else read statically)

- **The HUD outlives the windows over it** (LIVE). A left-side window (character sheet, culture) hides the
  bottom-left bar and leaves the top bar; the full-screen lifestyle window covers the top bar but its widgets stay
  shown and keep updating (gold moved under it as time ran); an event leaves every HUD panel shown.
- **Resources** (`resources` in hud.gui ~6715): one named widget per resource, shown or hidden by the game per
  government (gold always; provisions `IsLandlessAdventurer`, treasury `HasTreasury`, barter goods `HasBarterGoods`,
  herd `IsNomad`, influence for administrative, military `Not IsMerchant`, domain `Not IsLandlessRuler`). Gold's and
  prestige's tooltip is a tooltipwidget on an inner child (`widget_gold_breakdown_tooltip`,
  `widget_resource_value_tooltip` whose `MY_VALUE_LABEL` is "[concept]: [value]"); names as `game_concept_gold`,
  `_prestige`, `_piety`, `_influence`, `_renown`, `_provisions`, `_herd`, `_treasury`, `_barter_goods`,
  `_domain_limit`, `_soldiers`.
- **In progress** (`in_progress_systems`, hud.gui ~2156): flowcontainers with datamodels, built whole: great holy
  wars, raids on and by the player, wars (`InGameBottomBar.GetWarItems`, `GetWarScoreFraction`, click opens the war),
  voting session, schemes, activity or travel, inspirations, task contracts, diarchy, situations, struggles,
  epidemics. Several identify themselves only through a tooltipwidget.
- **Spiritual Fulfillment** (bottom bar, `faith_button_container`): its button shows only while the mouse is over the
  rite's, while the personal beliefs window is open, or for 5 s after a change (a load can count as one). LIVE: its tooltip and
  click answer while it is hidden, and the hub reads it so.
- **Alerts and diplomatic items** (top bar, dynamicgridboxes, built whole): `InGameTopbar.GetAlertItems`
  (`CGuiImportantActionItem`: tooltip, click runs the action, right-click dismisses) and `GetDiplomaticItems`
  (`CDiplomaticItem` and its reply / end-of-war / end-of-combat subclasses: tooltip with the time-out, days left
  shown under 30, click opens; right-click on a `CInteractionReplyItem` ANSWERS it, posting a
  `CReplyCharacterInteractionCommand` (answer 1, or 4 when the pending interaction's +0x55e is set; read whole
  2026-12-07), while end-of-combat removes its result and end-of-war is dismissed). **Tips** (`action_items`, Tab = `action_list`): `ActionItemHandler.GetGuiActionItems`,
  groups of `ImportantActionItem` (label, tooltip, click, right-click Dismiss, hover MarkAsRead).
- **Where a message goes**: its type (common/messages) names a filter (common/message_filter_types) whose `display`
  is feed, toast, popup or hidden, overridden by the player in Message Settings (`CMessageSettings::AccessSetting`,
  the setting's +0x11 byte is auto-pause). By default only `custom_message` is a popup.
- **Toasts** (LIVE): one at a time on layer `toasts` (`toast_container_widget`, `toast_content`: title, desc, a
  Message Settings button, a dismiss button whose right-click dismisses all); the rest wait in
  `CToastMessageHandler`'s queue (+0xc0 items of 0xfb8 bytes, +0xcc count, each item's countdown +0xfb0).
  `OnShowNextMessage` sets the countdown to `NGraphics::NGui::TOAST_MESSAGE_TIME_SHOWN` (11 s); `UpdateMessages`
  (read whole) counts down in real time and dismisses at zero or below unless +0xe0 is set, which
  `StartDelayingMessage` sets (the hover's `onmousehierarchyenter`) and `StopDelayingMessage` clears (at least 1 s
  more). The define's "< 0 for manual dismissal" is NOT implemented: -1 dismissed a toast at once (LIVE). Seen live:
  a toast hid itself 13 s after it came, the game paused.
- **The message feed** (LIVE): `MessageFeedHandler.GetItems` in a vbox, built whole; each entry a button "title,
  date" (click expands, right-click marks to delete), a text area with the description, dismiss and dismiss-all
  (Ctrl+Shift+F, `dismiss_all_notifications`). Entries stay `MESSAGE_FEED_DAYS_SHOWN` (120) game days; none are
  added while the mouse is over the feed. Merging: see "Merged messages" below.
- **Message popups** (LIVE): `window_message_popup` on the middle layer, a real window that stays until closed: the
  title, the arrival date, the description, Message Settings, Close and Confirm (both `MessagePopup.Close`).
  `CMessagePopupWindow` (read whole: `Close`, `Show`) keeps a queue (+0xc0 pointers, +0xcc count); Close takes the
  front message (the last one moves into its place) and shows the next, or closes the view; Show plays the sound and
  pushes the auto-pause state when the filter auto-pauses. `CMessagePopupHandler` is a different thing: the queue
  that spawns event windows.
- **The console** (LIVE, probe `console`): `CConsoleCmdManager::AccessInstance()->Execute(words)` (read whole;
  returns { bool; CString answer at +8 } through x8). The manager's +0xd0 byte = not debug mode (most commands
  answer "Command available only for developers."; `help`, `effect` and the tweakables work anyway), +0xd1 =
  ironman or multiplayer (all refused). A first word that is no command is looked up as a tweakable: every define is
  one, named `NGraphics.NGui.TOAST_MESSAGE_TIME_SHOWN` style; `NAME VALUE` sets it, `NAME` prints it (both answer
  "failed: Value N", but the value is set).
- **Shortcut on a widget**: `CPdxGuiWidget::AddShortcut` keeps the name at +0x318 and the manager's id at +0x330;
  `CPdxGuiShortcutManager::GetShortcutString(id, key&, mods&)` (context +0x3b8) gives the key's text, as tooltips
  show it (`PDX_TOOLTIP_SHORTCUT`). The game's keys: gui/shortcuts.shortcuts.
- **Pause and speed** (read whole 2026-11-20; LIVE through the mod's keys): `IsManuallyPaused()` is the byte at
  +0x20 of `g_CurrentJominiIdler`; `IsPausedByEvent()` asks the event queue (and the tutorial);
  `GetCurrentGameSpeed()` is `g_CurrentGameState`+0x60 plus one (1 to 5; 0 with no game), named by the loc key
  `CURRENT_SPEED_TEXT_<n>`. Setting the speed posts a `CSetGameSpeedCommand` (`OnSetGameSpeed`): it shows a frame
  or more later. The date's tooltip (`CURRENT_DATE_TOOLTIP`) ends with the event's pause reason when an event
  paused the game, and with "Click to toggle pause" otherwise. The date as shown: `date_text_sp` in
  `timeline_widget`.
- **The views behind the windows** (read whole 2026-12-01; LIVE the same day, `core views`): every in-game and
  front-end view is a `CPdxGuiReloadableWidgetBase`, whose +0x60 is the root widget of its .gui file
  (`Clear` destroys it; `CJominiReloadableView::IsShown` and `CJominiFrontEndView::IsShown` test its hidden flag).
  In-game views are `[CIngameInterfaceHandler+0x90+v*8]` by EIngameView (Setup: army 6, character 8, interaction
  menu 0xa, Grant Titles 0xf, Revoke Title 0x10, in-game menu 0x29, Load 0x2a, Save 0x2b, Exit 0x2c, tutorial 0x2f,
  kill list 0x52, memories 0x62, message pop-up 0x8a, the HUD's top bar 0x7b, outliner 0x46, ...). The front end's
  handler keeps nine at +0x10 to +0x50 (main view +0x10, multiplayer +0x20, load +0x28, game setup +0x30, MP game
  setup +0x38, credits +0x48, Ironman save +0x50). LIVE: each view's widget IS the surface the modelled screen reads
  (character_window in middle; mainmenu_panel_bottom in _layer_; ...), hidden while the window is closed. Two
  views make windows of one name: `save_game_window` is CSaveGameWindow's in a game and
  CFrontendIronmanSaveGameWindow's in the front end.
- **Windows kept elsewhere** (read whole 2026-12-01; LIVE the same day, `core views`, front end and in game):
  each is a `CPdxGuiReloadableWidgetBase` too (its window at +0x60). The settings window: `CFrontEndMainView`+0x2c0
  in the front end, `CPauseMenu`+0xd8 in a game (two objects). The interface application (`AccessInterfaceInstancePtr`)
  keeps the game rules (+0x980), the encyclopedia (+0x978) and the achievements' UI (+0x968; its window at +8).
  Join Game is the multiplayer view's server browser gui, an object inside it at +0xb0. The in-game lobby: the
  in-game handler's multiplayer handler (inside it, +0x50) keeps it at +0x10. The account window is a `CLoginView`:
  the main view's account status widget (+0x2b8) keeps one at +0x20, the in-game handler another at +0x16a00.
  Events: the in-game idler's gfx (+0x10) keeps the `CMessagePopupHandler` at +0x28, which keeps every open
  `CEventWindow` in an array at +0x18 (count +0x24) and a full-screen event's `CSplashWindow` at +0x10; their window
  is at +0x70 (the base inside them at +0x10). LIVE: a character event and a letter open at once, both listed.
  The toasts' `CToastMessageHandler` (in-game view 0x7d) has `toast_container_widget` as its window. The game's small
  dialogs (`CGameDialog`: `CBasicConfirmationPopup`, `CBasicInfoPopup`, `CImageInfoPopup`, `CRenamePopup`,
  `CDynastyPerkConfirmationWindow`, and the classes below them) are made in some seventy places, and every one that
  makes one hands it to `NPopups::AddToCurrentHandler` (read whole 2026-12-02; 86 callers): it appends a
  `CPdxScopedPtr<CUpdateable>` to the CURRENT idler gfx's `CMessagePopupHandler` array at +0x18, the event windows'
  array (in a game the `CIngameInterfaceIdlerGfx`'s +0x28, in the front end the `CFrontendInterfaceIdlerGfx`'s +0x10,
  made in its constructor). A `CGameDialog` is a `CUpdateable` at 0 with its `CPdxGuiReloadableWidgetBase` at +0x10,
  so its window is at +0x70 (`IsShown`); the mod tells it from an event window with the compiler's dynamic cast.
  `CGameDialog::Setup` also makes the dialog the window's data context (`SetDataContexts(null, this,
  SPdxDataType<CGameDialog>)`: widget +0xe0 the data properties, their contexts an array at +0xa8 of 0x30 each, the
  type index at +0x28), a second way to know one, not used. The window is made by name from the .gui file
  (`PdxGuiCreateWidget(context, file, name)`), so a mod cannot rename a C++-made window without the game failing to
  make it: what a mod CAN do is move it (another layer), or name another window the same. LIVE 2026-12-02: Disband
  Army's confirmation listed by `core views` in a game ("dialogs"); the front end's list read, empty.
- **The character window's traits** (read whole 2026-12-01; LIVE): `CCharacterWindow`+0xb28 is how many trait icons
  it shows, 5, or 0 for all; `ToggleExpandedTraits` (the "Click to expand" button after the icons) flips it, and
  `Show` sets 5 when the window was not already shown.
- **`GetCurrentIngameInterfaceHandlerIfIngame()` faults before the application exists** (2026-12-01, LIVE: signal 11
  at 0x190 on the core's first tick at start-up): it reads `CApplication::AccessInstancePtr()`+0x190 unchecked. The
  mod asks `AccessInstancePtr` first (`binding::ingame_handler()`).
- **A game is being played** when `GetCurrentIngameInterfaceHandlerIfIngame()` is not null (read whole
  2026-11-20 for the toasts: null outside a game, the application's state not 4 or the idler's gfx not a
  `CIngameInterfaceIdlerGfx`): the mod's test, `game::hud::in_game` (2026-12-01; an interface mod cannot change
  it). Where the binding cannot ask, the layer `hud_layer` having its child `ingame_topbar` (the test before). The outliner is `windows_layer/outliner_window`, a panel, not a window class: `q` toggles it.
- **The console's `effect` and the game-state lock** (read 2026-11-20, `ReadAndExecuteEffect`): it turns off the
  humans' read-only switch (`SScopedHumansDisableReadOnly`), then takes `CScopedGameStateLock(2)` around
  `CJominiEffect::Execute`. An effect that FAULTS there leaves the lock held (LIVE: the next save's loading thread
  waited in `CScopedGameStateLock` forever). The console probe now takes the lock itself, runs the command under a
  nested guard (`Services::guarded`) and always releases it (LIVE: after a fault, the save loaded again).
- **Random numbers belong to the simulation** (LIVE 2026-11-20): `effect start_scheme = { type = sway
  target_character = character:2008 }` from the main thread faulted at a null in
  `NRandom::CThreadLockedRandomAccessorBase::GetInteger`, called from `CActiveScheme::ExecuteOnInvalid`; error.log
  says "Calling global random function without having called ALLOW_RANDOM_IN_SCOPE in this thread". An effect that
  rolls dice cannot be run by the console probe as it is. The game's console itself QUEUES a command
  (`CConsole::BufferCommand` on `CConsole::_pInstance`) and runs the queue in `CIngameInterfaceIdlerGfx::
  UpdateWithGameState`, where random numbers are allowed: probe `queue` (LIVE 2026-11-20: `set_relation_friend` from
  `ordered_courtier` worked; its answer goes to the console window).
- **A group of people in the character window** (Family, Relationships; LIVE 2026-11-20): over each heading a
  button (`vbox_character_row_item`'s `expand_button`), shown only when the group has more than it shows (7, or 5,
  3, 2 for some), with "+N" beside the heading; it swaps the whole tab for that group alone (`*_expanded`), where
  the same button goes back.
- **Merged messages** (LIVE 2026-11-20): a message type with `combine_into_one = yes` (common/messages: diseases,
  artifacts gained, scheme agents, vassal contracts, trade, merits...) arriving while one of its type is in the feed
  is folded into that entry, with no new entry, animation or sound. The entry stays ONE `CPlayerMessageItem`: its
  description is rewritten by the type's own text, "You, You and 1 other gained the Trait ...", then "and 2 others",
  where "N others" is a `#tooltip:message_consolidation_names` format link whose tooltip is "Others" and
  `[PlayerMessageItem.GetConsolidationNames]` (with `GetConsolidationCount`). The parts are not kept as messages.
- **Lower-case `tooltip:` format links** (read 2026-11-20, `CPdxGuiTextWidget::TooltipEvent`): the text widget asks
  `CPdxGuiGfxTypeTextWidget::GetTagForPosition` for the tag under the mouse; a `TOOLTIP:` tag goes to the context's
  tag callbacks (what `game::link_tooltip` calls), while a `tooltip:KEY` format is localized as KEY in the widget's
  own data context. So the second kind is reachable only through a tooltip event AT THE WORD'S POSITION (LIVE: the
  mod scans the text's local area, `widget+0x128` width and `+0x12c` height, in steps of 3 with
  `GetTagForPosition(local, TooltipTag, out)`, which gave `message_consolidation_names at 106,10` and
  `GAME_CONCEPT,trait at 22,31`; maps that point with `MapLocalPositionToScreenPosition`, and sends a tooltip event
  with the screen position at +0x14: "Others", then the names). `game::format_link_tooltip`, `core tags NAME@ANCESTOR`.
  Inside a tooltip that is a widget of its own (the holding tooltip's "Supply Limit: 4185", the men-at-arms size
  buttons' maintenance), the text hangs from no parent and, freshly filled, is not laid out until drawn: the mod lays
  it out as drawing does (`CPdxGuiGfxTypeTextWidget::UpdateTextRenderDataIfNeeded(text data +0x250, GetText,
  size +0x128)`, read whole; the text fields call it outside drawing too) and asks while the tooltip is filled in.
  LIVE: the supply link answered "Supply Limit: 4185", "Base Supply: 2000", "Great Hall (Thomond): +200"... A
  tooltip that is only text has no widget: the game shows its words in its default tooltip window, and
  `CPdxGuiContext::UpdateActiveTooltip` (read 2026-11-20) only sets that window's text, carrying no data of the
  widget the tooltip came from, so the game answers such a link with global data alone. The mod does the same with
  the text engine (LIVE with a throwaway test mod: "Link test", "The player is Petty King Murchad of Munster.").
  The console's `reload localization` reloads the game's texts without a restart.

## Characters of other kinds in the character window (LIVE 2026-11-21, Mac)

- The dead: after the age, `hbox_character_view_name_age_health` has two icons, health (living) then the death's
  (`CHARACTER_DEAD_TOOLTIP`: "Died of ... on ... at age N (born ...)"); a person's box has `is_dead` with the same.
- A portrait's tooltip (gui/shared/cooltip.gui): name and age, `character_relation_to_you` (empty when there is no
  relation to the player), then `AI_personality` ("Balanced"; none for players).
- No realm: `realm_info` still shows, `realm_shield` is a box whose button is hidden, and `name_and_stats` says
  `character_title` "Unlanded" and `government_type` "In <place>" / "At X's Court in Y" / "Imprisoned by X in Y".
- A treasury (`treasury_icon`, Character.HasTreasury); beside it a trading realm's company size, highest trade
  expertise (`widget_trade_good_category_tiny`) and profit routes; trade posts (`trade_post_icon`).
- `liege_opinion`, under the liege's and the host's portraits: the window's character's opinion of them. The spouse
  or co-ruler (`GetSecondaryCharater`) has its opinion and its words in `secondary_widget`, a box without a portrait.
- The console's `character:N` is a history ID ("Historical ID" in the debug tooltip), not the runtime ID.

## Sounds (read statically 2026-11-20; LIVE the same day, Mac)

- The .gui plays a sound from a click with `PlaySfxEvent( 'event:/...' )` (window_character_lifestyle.gui), a static
  function of the game's: `CPdxAudio2::AccessInstance()` (the global `(anonymous)::pAudioContext`), then the
  context's virtual `GetEventInfo(path, true)` (slot +0x80; FMOD Studio's `getEvent`), then
  `CEventDescription::PlayAndRelease`. It does not check the context for null; an unknown path is logged
  ("PdxAudio2: couldn't get event info '...'" in game.log) and plays nothing. LIVE: a made-up path logged that
  line, the window sound did not.
- A window's own open and close sounds are its `_show` / `_hide` states' `start_sound` (gui/shared/sounds.gui):
  `Sound_WindowShow_Standard` / `Sound_WindowHide_Standard` (about a hundred windows),
  `event:/SFX/UI/Generic/Windows/sfx_ui_generic_window_standard_show` and `..._hide`; `_Small`, `_Sidebar` and
  `_Suggestion` are a few windows' own.
- A button's click sound is its own (`CPdxGuiButtonBase` +0x898, `PlayClickSound`), and its right-click sound
  another (+0x8a0); a portrait has no right-click sound, so a right-click on one is silent in the game too.

## The character window's full lists (read statically 2026-11-20; LIVE the same day, Mac)

- One place for a full list: the window's lower half, where the tabs are shown only while `AreNoneExpanded`. Each of
  relations (Show all: `ToggleExpandedRelation('friends')`...), traits, titles, claims, diplomacy (its toggle also
  sets the map mode) and modifiers has a scrollbox `<name>_expanded` and a toggle; opening one closes the others.
  The game forgets them when the window closes (seen: Escape, F1 shows the tabs).
- Modifiers: `modifiers_grid`, a fixedgridbox of 2x2 slots, inside the button group whose onclick is
  `ToggleExpandedModifiers`; "+N" there (`CHARACTER_WINDOW_EXTRA_MODIFIERS`) counts the rest. `modifiers_expanded`
  lists all, each with its name, its description, and for a stacked one "Stacks: N" or a stack list with a tooltip.
- Diplomacy (`diplomacy` in `realm_info`): a fixedgridbox `diplomacy_items` of 2x2 slots of coats of arms (each
  named by its tooltip, a war's `warscore` text beside it) and NO count of the rest; the heading's button runs
  SetMapMode(diplomatic_relations, or realms when closing) and ToggleExpandedDiplomacy. `diplomacy_expanded` lists
  every item: a button group (OnClick, the item's tooltip) with the coat, the war score and the item's words
  (`DiplomacyItem.GetInfo`, several lines, the first "Attacking X in the Y" / "Allied to X"), and two portraits of
  the characters behind an alliance (`reason_characters`).
- Every full list is its heading (a text) over its data model's box, beside spacers; the box's children are the
  entries.
- Titles and claims show eight; the "+" button beside the heading reads "+N" past eight and toggles
  `titles_expanded` / `claims_expanded` (entries in a box named `titles_box_bishop` in both).
- The interaction menu: a category keeps its `common_interaction = yes` interactions in the menu and the rest in a
  second array; "N more..." (`SInteractionCategoryItem::ShowMoreInteractions`) fills the one side container
  (`more_interactions_container`) with that category's rest, replacing another category's. LIVE: opening "6 more..."
  closed "35 more...".

## Clickable words in a text (read statically 2026-11-20; LIVE the same day, Mac)

- A text's `ONCLICK:CHARACTER,32650` tag around words makes them clickable (beside the `TOOLTIP:` tag that gives
  their tooltip). CPdxGuiTextWidget::MouseButtonReleaseEvent finds the tag under the pointer (GetTagForPosition with
  `OnClickTag`) and calls CPdxGuiContext::CallTagOnClickCallbacks, whose one callback in a game
  (CIngameInterfaceHandler::Setup) is NClickableTag::ClickableTagCallback: a table of 20 prefixes (CHARACTER, TITLE,
  FAITH, RITE, CULTURE, PROVINCE, DYNASTY, DECISION...) each with a handler that reads only the rest of the tag, opens
  its view and plays the link's sound. The mod calls ClickableTagCallback with the tag (`game::click_tag`). LIVE: a
  memory's "Diarmait Briain" opened his character window, and the unpinned memories window followed him.

## Memories (read statically 2026-11-20; LIVE the same day, Mac)

- `memories_window` (top layer, gui/window_memories.gui), opened by `ToggleGameViewData('memories', id)`. That
  onclick is on the INNER button of the character window's `open_memories` (`button_memories`, its last inner
  button); the outer `button_normal` has only the tooltip, and a click on it does nothing. The same for
  `open_barbershop` (`button_barbershop`) and `open_focus_button` (`highlight_icon_lifestyle_focus`);
  `open_kill_list` likewise (`button_kill_list`, ToggleGameViewData('kill_list')); `open_inventory`'s and
  `open_royal_court`'s outer buttons are themselves the ones with the onclick.
- The kill list (`kill_list` in the middle layer, gui/window_kill_list.gui; `artifact_kill_list` for an artifact):
  a window beside the character window, "<name>'s Kills", a character list (filters, Sort by: Death Date, order;
  `characters_grid`) whose entries hide age, relation and opinion and show how each died
  (`CHARACTER_DEAD_TOOLTIP_HIDE_KILLER`: "[Character.GetDeathReasonHideKiller|U] on $CHARACTER_DEAD_TOOLTIP_DATE_INFO$").
- The list: `paper_contract`, a vbox with the datamodel `GetFilteredMemories` (all built); each entry an icon, a
  text (`MEMORIES_WINDOW_ENTRY`, people as ONCLICK/TOOLTIP:CHARACTER links) and the date. Empty:
  `CHARACTER_HAS_NO_MEMORIES`.
- The order shows only as the sort icon's frame (`MemoriesWindow.IsListOrderDescending`): CMemoriesWindow is the
  in-game view 0x62 (+0x90 + v*8 of CIngameInterfaceHandler), the flag its byte +0x10d (ToggleListOrder flips it).

## Parts the game shows only under the mouse

- The character window's own buttons (customize, memories, lifestyle, inventory; `character_buttons`) are shown only
  while the variable `show_character_buttons` exists, which the main portrait's states set and clear
  (`_mouse_hierarchy_enter` / `_mouse_hierarchy_leave`, window_character.gui ~83). `CPdxGuiWidget::TriggerAnimation`
  with the state's name runs it as the mouse would (PdxGuiFindAnimation, then PdxGuiTriggerAnimationImpl queues it;
  its on_finish runs a frame or so later): LIVE 2026-11-20, the four buttons showed and Inventory opened. Look for
  `_mouse_hierarchy_enter` and `onmouseenter` elsewhere when a part seems missing.

## The Realm window (LIVE 2026-12-20, Mac, the walk save's petty king; the .gui in build/research/realm_council_court.md)

- `my_realm_window` (window_my_realm.gui), CMyRealmWindow. The column holds the header, the realm's part, the tab
  buttons (four unnamed `button_tab`; a merchant's are others), the tab's own top part, then the scrolling body
  `my_realm_body_tutorial_uses_this`, then the income footer. Every tab's body is in the one scroll area, shown by
  the variable `bookmark`; the window keeps its tab when reopened.
- The income footer is a table whose rows are named only by an icon (`CPdxGuiIcon` first in each row's box); its
  rows' names are the icons' tooltip keys in the .gui: MY_REALM_WINDOW_TAXES, LEVIES, HERD, BARTER_GOODS (the last
  two hidden for a feudal ruler), each "@icon! [concept|E]".
- Subjects: each vassal or tributary is a card in a grid (`tutorial_highlight_vassal`, `tutorial_highlight_tributary`
  entries), which `lists::is_character_grid` accepts. A card: the name text, `skills_grid` (five `value` texts in
  the order diplomacy, martial, stewardship, intrigue, learning), the title's coat of arms, the portrait, the
  opinion in `tutorial_highlight_character_view_opinion_heir`, `character_relation`, realm size, the directive
  button, `subjects_contract_button`, and the obligation levels: "@gold_icon! [OBLIGATION_LEVEL link] Normal" then
  the amount.
- Laws: a law that can be changed is a card (`widget_my_realm_law_item`): "<group>:" and the law's name (a
  `TOOLTIP:LAW,<key>` link), a whole-card button and a change button (both `OpenGameViewData('law_change', ...)`),
  and a number (`GetNumberOfAvailableLaws`). The crown authority laws are icon buttons with the law in the tooltip.
- A link's key often localizes as it is: `TOOLTIP:VASSAL_STANCE,courtly` ("Courtly"). An obligation's key
  (`feudal_government_taxes`) localizes to "[GetGovernment(...)...] [taxes|U]", unevaluated.

## The Council window (LIVE 2026-12-20, Mac; the .gui in build/research/realm_council_court.md, 2)

- `council_window` (window_council.gui), CCouncilWindow; `my_council` holds the player's council (`council_refresh`
  the liege's, for a vassal). A seat's card has no name: its `title` text (the position, its tooltip the position's
  description) and the councillor's first name are in one box, the portrait (`councillor_portrait`) in a box beside
  it; the opinion in another (`tutorial_highlight_portrait_opinion`). The main skill is `skill_icon` and
  `skill_value` in a `skill_icon_label` whose tooltip is the skill's breakdown; which skill it is shows only as the
  icon's frame (`[SkillItem.GetFrame]`, 1 diplomacy, 2 martial, 3 stewardship, 4 intrigue, 5 learning; read live).
- The tasks (`council_position_tasks`) are push buttons, the chosen one pressed in; a task that cannot be chosen
  is an icon whose tooltip is a widget (`invalid_potential_council_task_icon_tooltip_widget`).
- An icon's picture: CPdxGuiGfxTypeImageSprite keeps its CPdxGuiImageSprite at +0x48 (a push button's at +0x80);
  the frame at the sprite's +0x94.

## The Court window (LIVE 2026-12-20, Mac; the .gui in build/research/realm_council_court.md, 3)

- `court_window`, CCourtWindow. The tabs are buttons in the box of `court_positions_tab_button_tutorial_uses_this`.
- Court Positions: `court_position_items` (a fixedgridbox, 13 entries for the walk save's petty king); an entry is a
  card: two portraits (one shown), the hover buttons `fire_courtier`, `replace_courtier`, `automate_position` under
  the hidden one; an empty card's appoint button beside the portrait (its tooltip the requirements, empty when
  allowed); the position's name and the employee's short name; the aptitude ("Poor", its tooltip "Aptitude: Poor
  ...") and the salary; `task_items`, each entry an icon (the active task's ring, hidden otherwise) and a round
  button whose tooltip is the task's name and effects. The card's `_mouse_hierarchy_enter` runs
  `GetVariableSystem.Toggle( CourtPositionItem.GetItemId )`: run twice, it hides the buttons again.
- The relation text of a court position holder repeats the position: its name as a link, then an icon in the same
  link (`TOOLTIP:COURT_POSITION_TYPE,court_physician_court_position`).


## Window order, panels and artifacts (LIVE 2026-12-20, Mac, the walk save)

- A layer's children keep a fixed order: a window opened later can sit at a lower index than the one it was opened
  from (the dynasty's members, `dynasty_house_members_view`, under `dynasty_house_view`). The mod stacks a layer's
  windows in the order they were opened (`game/scan.cpp`, stack_by_opening).
- Panels that open beside a window are child windows of it, not windows of the layer: the Knights window's
  `knight_permissions`, the House window's `houses_list`. A model reads them as a stop of its own.
- The navigator has no focused row while a screen builds: a model that wants the row focus was on asks in
  `on_update` (between renders).
- Artifacts: the console's `effect create_artifact_*_effect` makes none (the weapon one faulted inside the probe);
  the debug events `debug.0301` (a sword), `debug.307`, `debug.317` (a brooch, a crown) make them. A filled inventory
  slot's tooltip starts with the artifact's kind, its name second. An empty court position's portrait tooltip names
  the position like a person; the `portrait_unknown_head_small_glow` button is what shows it is empty.
- A dynasty legacy unlocked has no button and no words: its slot shows a box whose tooltip is the legacy.

## Message Settings (LIVE 2026-12-20, Mac, the walk save; game/gui/window_message_settings.gui)

- `window_message_settings` in `middle` (CMessageSettingsWindow). The tabs are a variable (`settings` or `log`), not
  a tab control; the settings' box holds the column headings (texts "Filter Group", "Appearance", "Pause" and the
  search field between them) and `message_group_scrollarea`.
- The groups (`message_groups_container`, one `vbox_message_group_foldout` each) fold with their first button
  (`button_expandable_toggle_field`, "Character (10)"); the game unfolds each when it builds it. A group's kinds are
  a fixedgridbox `filters_in_group` that builds only what the scroll area shows (Family's 7 had 5 built). A kind is
  a text (its name; its tooltip what it is), a dropdown (Toast, Feed, Pop-up, Never) and the check box
  `toggle_auto_pause`. The same kind's name can be in two groups (a duplicate id when keyed by the name alone).
  While the search field holds text, `serach_text_filter_container` (sic) lists the matching kinds with no groups.
- Changes are kept by Apply Changes (`SaveAndClose`); Close asks first when something changed.
- The log: two unnamed fixedgridboxes (whole and compact, one shown), newest first, at most 75 messages
  (`MESSAGE_HISTORY_LOG_MAX_MESSAGES`, common/defines/graphic/00_graphics.txt). An entry: title (its tooltip the
  description and whom it is about), date, a button to its kind's settings, Discard, then the description and the
  portraits and coats of arms. A message sent by the console's `send_interface_message` lands in it at once, the
  game paused; the walk save's log is empty.

## The Ledger (LIVE 2026-12-20, Mac, the walk save; the .gui in build/research/ledger.md)

- `ledger_window` in `middle` (CLedgerWindow). The bookmarks are unnamed buttons, each holding `tab_icon_texture`,
  named only by their tooltips. A tab's list is the fixedgridbox `gridbox` (one shown at a time); the toolbar's sort
  is `sort_buttons` > `sort_options` (a dropdown whose active item holds the `sort_order` button); the filters are
  the child window `ledger_filter_window` (its dropdowns are named `sort_options` too).
- The sort icons over the list are named by what they sort, and the game sorts by the name
  (`LedgerWindow.SortBy(PdxGuiWidget.GetName)`); their tooltip is "Sort by" and the text of `sort_l_<name>`, which
  holds concept links (`[gold|e]`): the mod evaluates `[Localize('sort_l_<name>')]` as the game does. The icon over
  the column sorted shows a box of two icons (`ledger_sort_icon`).
- The lists' lengths (the podium button's number): 6 wars, 410 artifacts, 42,303 characters, 7,298 houses, 7,040
  holdings, 6,697 counties, 1,842 duchies, 104 faiths, 255 cultures, 21 known killers. Never built whole.
- Screen positions: an entry is two lines (a war's casus belli, sides and length over its numbers; a character's
  name, skill, age and place over theirs), or one (an artifact). The numbers stand under the sort icons: centred
  ones up to 15 pixels left or right of the icon's position, a wide cell's number up to 74 right of it (a war's
  soldiers, after the side's coat of arms). Numbers under no icon (a county's districts) stand between. A holding's
  headings are a row of their own in another order and do not stand over its numbers (Tax at 1060 over Loot's cell;
  the cells some 60 pixels right), and each number has its own icon: named by their tooltips (value breakdowns,
  whose first line names them: "Total Tax: +10.4").
- Two cells are the game's placeholders: the Rich characters' prosperity "dev", the counties' "+2.2" (its tooltip
  names it "Prosperity").
- An entry's own button is the entry itself (a war) or its first child button; Enter on a war opened its overview
  (LIVE).

## A grid's whole list (read statically and LIVE 2026-12-20, Mac)

- `SGridBoxDataHandler::Update` asks the data model for its size (vtable +0x30: columns and rows as one CVector<int,
  2>) and calls `CPdxGuiGridBox::SetForcedMaxSlotsUsed` with each less one: +0x3e8 holds the last slot of the whole
  list (two ints, stored swapped as the items' slots are when +0x3f1 is set), +0x3f0 the byte saying it was forced.
  With no data model, `RecalcCurrentMaxSlotsUsed` keeps there the largest slot built. `game::grid_extent`; checked by
  `core rowcheck` (every grid's built entries inside it, a grid that builds all of them filling it exactly; 0x3d8
  in its place failed). A fixedgridbox's scroll bar runs from its first row at the top of the view to its last at
  the bottom: `scroll_grid_centre` puts an entry in the middle of the rows built (LIVE: Down through 17 of 42,303
  characters and back).

## A market's window (LIVE 2026-12-20, Mac, the walk save; the .gui in build/research/trade_market.md)

- `trade_market_window` (CTradeMarketWindow, `middle`): only `main_content`, `market_header`,
  `market_balances_tutorial_uses_this` (the goods), `merchants_sorting`, `sort_order`, `sort_trade_market_merchants`
  and `tolls_subwindow` have names. `main_content`'s box holds, in order: the header, the good picked, the goods, the
  owner's strip, the prosperity and toll. The panels (Trade Posts, Profit Routes, Distribution Routes, Tolls, the
  traders) are the window's other children, one shown at a time.
- A good is a button in a flow container of buttons (its category's goods). Its name is in no text: the button's own
  tooltip (shown when the market has no balance for it) starts with the name; else the tooltip of the box inside it
  that holds its icon and number starts "Cattle Surplus: 51.5" / "Iron Need: 11". The category is the flow's sibling
  cell: its tooltip widget starts with the category's name, its number text the need; "Misc." is a text there.
- The needs list's cells are texts: "check_icon!" when met (said as nothing), a number still needed, "0" for no need,
  "-" on the line folding holdings with no need. The column headings are icons with tooltips ("Total need for
  Cattle", "Total need for the Beasts of Burden category").
- A route's capacity "20/38.8" is a bare text whose box has the tooltip "Capacity: ..."; the toll's level ("Medium",
  "Exempt") is a text beside an icon with no tooltip.
- A list entry with one portrait in it: WindowRows::add_portrait takes the largest box around the portrait holding no
  other portrait as the person's own, and the person's row refers to it, so add_part on a part holding such entries
  reads each entry as its person alone. Read each entry with add_part(entry, people_last) first.

## Title history, the Trade window, windows' order in the replay (LIVE 2026-12-20, Mac, the walk save)

- `title_history_window` (CTitleHistoryWindow, `middle`): `characters_grid` (a fixedgridbox of the holders, newest
  first) whose entries have `date`, `holder_name` (hidden when no one held it), `title_state` ("Inherited",
  "Destroyed"), `type` (the house's name); the portrait's own box holds the coat of arms of the holder's realm.
- `trade_window` (CTradeWindow, `windows_layer`): `header`, then a box of `button_tab`s (each with a `tab_name`),
  then the tab's box. Client Merchants: `character_list` > `characters_grid` (a vbox, all built), a card per client:
  the portrait's box (portrait, the company's coat of arms, opinion), the name, `company_size` (its tooltip the
  company's law), the tax (`hbox_vassal_gold_tax`, its tooltip "Total Tax"), the interactions by name
  (`suzerain_modify_tributary_contract_interaction`, `grant_merchant_charter_interaction`,
  `commission_trade_route_interaction`). A person's portrait tooltip's first line can be their opinion ("+16"):
  look for their name in every line.
- A market's header button (`button_trade_market_group_header`, trade_needs.gui 899): the location's coat of arms,
  the name, `unmet_needs` ("Unmet Needs:" and up to five boxes whose tooltip widget starts "Your Holdings needing
  Cheese"), a "+" icon for more.
- Two windows of one layer (a title's view and its history, both `middle`): the mod stacks them in the order they
  were opened, which the game's tree does not show; a snapshot keeps each one's place (`scan.window_place`), or the
  replay put the title's view over its history.

## Personal Beliefs (LIVE 2026-12-20, Mac, the walk save; game/gui/window_personal_beliefs.gui)

- `window_personal_beliefs` (CPersonalBeliefsWindow, `middle`; the game's key `hud_personal_beliefs`, Ctrl+Alt+R).
  The named parts: `header`, `personal_tenets_tutorial_uses_this` (the held tenets' scroll area, one
  `hbox_personal_tenet_slot` per slot), `spiritual_fulfillment_tutorial_uses_this` (the value, the level, whose
  tooltip widget is `fulfillment_tooltip`, and a bar of the levels' thresholds -95 to 95 with
  `highlight_current_level`), `personal_beliefs_right_side_tutorial_uses_this` (`tabs`, hidden while picking; the
  picking heading with its Cancel; the Tenets tab's sort and foldout groups; the Doctrines tab).
- A tenet is drawn alike in a slot and the list: a column with the banner (`widget_browse_tenet_banner`: a button
  with no words, the popularity badge `FAITH_TENET_ITEM_POPULARITY`, an icon only, its tooltip
  `FAITH_TENET_ITEM_POPULARITY_TT` "Tenet Popularity: Neutral (111)"; in the list also
  `PERSONAL_TENET_BANNER_FULFILLMENT`, the bare fulfillment "+10") beside a column of the name and the short
  description. Nothing in it is named. A slot's tooltip (`personal_tenet_tooltip`) is on the tenet's own hbox; a
  list entry's on the `widget` around it, which also holds two `button_standard`s (add, swap) shown only while
  picking (`SelectNewPersonalTenet`), disabled for a tenet not allowed. The swap's Cancel has
  `shortcut = close_window`: Escape stops picking without closing the window.
- The Doctrines tab: foldouts ("Main Doctrines", "Special Doctrines"), each kind a box of its name over a box of its
  doctrines, each an hbox of the name and a box with its state ("Main Doctrine", "Rite Doctrine", "Known",
  "Not known"); the doctrine's tooltip is on the name text.

## A holy site's window (LIVE 2026-12-20, Mac, the walk save; game/gui/window_holy_site.gui)

- `holy_site_window` (CHolySiteWindow, `middle`, over the faith window; Escape returns to it). The window's frame
  holds two boxes: the site's (`header`, the holder, the name, the building, `holy_site_slots`, a scroll area of the
  effects and the faiths, the decisions) and the inventory (its own `header` "Inventory", shown while the variable
  `holy_site_inventory` is set by the round button whose text is the count of enshrinable artifacts;
  `equippable_artifacts_list`, a fixedgridbox, or "You have no artifacts that can be enshrined here."; "Action
  effects"; Remove Relic and Enshrine Relic).
- The holder: an hbox with tooltip `FAITH_HOLY_SITE_HOLDER_TOOLTIP` (the realm, "Ruler: ...", "Faith: ...", then
  whether it benefits the faith) around `faith_button` (no tooltip of its own; opens the holder's faith) and the
  realm's coat of arms. The name (`name_held` or `name_notheld`) and "Eminent Holy Site for Catholicism" sit in a vbox
  with tooltip `HOLY_SITE_TYPE_TOOLTIP`.
- An enshrined artifact (`enshrined_artifact_button`, a `button_artifact`): its label is the rarity's levels ("IV");
  its tooltip's lines are "IV", "-", the kind ("Illustrious Pedestal Item"), the name, then the effects. An empty
  slot is `empty_slot_button` ("Holy Relic Slot").
- Each faith is a `show_faith_info` with `faith_name` (a link) and `religion_faith_name`, under "Holy Site for Faiths
  (4)" and "Holy Site for inactive Faiths (14)".

## Arrange Marriage (LIVE 2026-12-20, Mac, the walk save; game/gui/interaction_marriage.gui)

- `marriage_interaction_window` (CMarriageInteractionWindow, `middle`; its data is the interaction confirmation's,
  `MatchmakerInteractionWindow`). Under the header a box of the sides: each a box of the portrait's box
  (`left_main_portrait`, `right_main_portrait`, `right_background_portrait` for the recipient deciding for the
  spouse) and a caption text ("Spouse", "Recipient"); then `clear_marry_off_character`; once both are picked the two
  prestige texts (`MARRIAGE_PRESTIGE_TOOLTIP_OUR`, `_THEIR`). An empty side's portrait says "No Character".
- `character_list` (shown until someone is picked): the Matrilineal and Grand Wedding check boxes (Grand Wedding only
  with two DLC), the prompt, `marriage_window_character_list` (lists.gui's header, `characters_grid`).
  `marriage_info_and_send_offer` (shown once picked): `info_about_marriage` (`marriage_info`, `children_info`,
  `alliances_label` and `alliance_grid`), the options, the answer and Send Proposal. Enter on a candidate picks them
  (no proposal is sent).

## Modify Vassal Contract (LIVE 2026-12-20, Mac, the walk save; game/gui/interaction_modify_vassal_window.gui)

- `modify_vassal_contract_interaction_window` (CModifySubjectContractInteractionWindow, `middle`; the interaction on a
  vassal). Under the header an hbox of `obligation_level_negotiation` (the paper, `default_subject_paper_contract`)
  and `contract_result_info`.
- The paper: `major_line_tree_levels` (per obligation a vbox of an hbox with the heading text over the level
  buttons, "Exempt" to "Extortionate"; the current one selected, those not adjacent to it disabled, the tooltip
  saying the effect and why), `minor_list_levels_radio_buttons` (Special Contract), `minor_list_levels_checkboxes`
  (a widget per right: its heading over a flow container of `button_checkbox` and its label), then an hbox of the
  signatures: a house's arms (a button group WITHOUT `coa_overlay`, so not game::is_coat_of_arms), then
  `liege_signature` or `vassal_signature`; then Reset.
- The result: `vassal_profile` (the portrait's box, the opinion, the realm's coat of arms; "Modifying the Contract
  of ..."), `no_effect_notice` (shown while nothing is proposed) or "Effects:" over the `effects` vbox, a box per
  level (its name, then a bar's box whose tooltip is the breakdown, the number, and a wordless button), the
  opinion line, Use a Hook, a note and the confirm (disabled with its reason).

## Create Men-at-Arms Regiment (LIVE 2026-12-20, Mac, the walk save; game/gui/window_menatarms_type_view.gui)

- `menatarmstype_view` (CMenAtArmsTypeView, `middle`, beside the military window). `types_grid` (a vbox, built
  whole) holds one `select` per kind: a `button_standard` that is pressed in (`down`) while its kind is picked but has
  NO onclick. The click is on one of two full-size `button_normal`s after the words: the first (shown until a kind is
  picked) calls `MenAtArmsTypeViewTypeItem.OnClick`; the second (shown after) triggers an animation and picks in its
  `_mouse_click` state's `on_finish` (game::click on it picked too, LIVE). Both carry the cost tooltip.
- `selected_maa` (shown once a kind is picked): `maa_regiment_info`, the same block as the regiment window's (stats,
  type, counters, `terrain_grid`: `terrain_label` "Terrain Effects:" beside a fixedgridbox of icons, each with a
  tooltip "In Hills" then its effects), the starting size and the confirm (its words the cost).

## Battles and sieges (LIVE 2026-12-21, Mac, the walk save at war with Desmond)

- The game opens the battle's and the siege's windows itself when a battle or siege of the player's starts. From the
  walk save, the war declared and the raised army marched on Tralee at the fastest speed, the battle's window opened
  0.8 s after unpausing and the siege's 2.4 s (both runs), before any event.
- `combat_window` (CCombatWindow, layer `top`, game/gui/window_combat.gui): `commander_info` with `left_commander`
  and `right_commander` (portrait with tooltip "Your Commander: ...", the realm's flag, `martial_value` with
  tooltip GetCommanderAdvantageDesc, "Attacker"/"Defender"); `troop_counters`: `left_soldiers` and `right_soldiers`
  (flow containers: the soldiers with the composition tooltip, then the routed soldiers with tooltip
  COW_TT_SOFT_CASUALTIES_LEFT/RIGHT, "Your Routed Casualties: 0") either side of the battle's name; `center_box`:
  `combat_phases` (tooltip the phase), `main_info` (the rolls with COW_TT_CURRENT_ROLL_LEFT/RIGHT, `advantage` with
  its description), `MAA`, `knights` (`left_knights`, `right_knights`, each a text with its own tooltip).
- `siege_window` (CSiegeWindow, `middle`, game/gui/window_siege.gui): no `header`; the top hbox is the fort's state
  icon (`blocked_icon`, tooltip the siege's description), `title` ("Siege of Tralee"), the winter, select-armies and
  select-holding button groups, Go to and Close. `progressbar_area` (the besieger `occupant_realm`, the bar, `time_left`,
  `defending_realm`), the fort level (tooltip on an inner hbox), the loot box, the soldiers' box (tooltip
  SW_TT_MEN_BALANCE_BASIC_INFO: "Number of Soldiers", "Besieging Army: N", "Garrison: N"; an army button per
  besieging army in `allied_unit_icon_item`, the garrison `defender_side`), `holding_info` (daily progress with
  GetDailyProgressTooltip, siege weapons, the siege event box with GetSiegePhaseTooltip, Assault Fort).

- `battle_summary` (CBattleSummaryWindow, `middle`, game/gui/window_battle_summary.gui), opened by the top bar's
  end-of-combat item ("Victory!", in the mod's Alerts). `outcome`, `name`, `date`; the gains (`gold`, `prestige`,
  `piety`, `warscore`, `contribution`: a `value` over a concept word); `commander_left`/`_right` with
  `left_realm`/`right_realm`; the loss bars `left_ratio`/`right_ratio`; each side's soldiers (hboxes with tooltips
  BS_INITIAL_SOLDIERS, BS_LOSSES, BS_SURVIVORS; the right side mirrored). Details: tabs Soldiers and Knights, a sort
  dropdown, phases (Total, Main phase, Pursuit); a heading row (two hboxes "Your Soldiers"+"K/L" and "K/L"+"Enemy
  Soldiers"; for knights three texts with expanders between) over a scrollbox whose hbox holds the left list, a
  divider and the right list. A regiment (`widget_regiment_left`/`_right`): its name and three numbers each with its
  own tooltip (kills, "Troops count. Remaining/Initial", losses; the right one in another order). Knights: Stats (a
  portrait, kills and prowess with tooltips, the opinion) and Events (the knight, the realm, "Kills" and ": 0" as two
  texts, prowess, what happened to them).
- `war_results` (CWarResultsWindow, `middle`, game/gui/window_war_results.gui), opened by the game when a war of the
  player's ends, the game paused by it as by an event (`IsPausedByEvent` true, the player's pause false: Space would
  run the game on). The outcome ("Victory") is the `header`'s `header_text` (the .gui's name "outcome" is lost to
  the header's own); `header_with_divider` (the war's name, the dates); `portrait` (the opponent, "Attacker" or
  "Defender"); `results` (the letter, `signature` with the house's sigil, `simple_desc`, the losses as in the war
  overview: three numbers a side each with its tooltip, `main_end_war_effect`, the contribution parts); `close_button`
  ("So be it", Dismiss). From the walk save the siege of Tralee ran about 8 s at the fastest speed before Desmond
  gave in; an event can come with it.

## The travel planner (LIVE 2026-12-21, Mac, the walk save; game/gui/window_travel_planner.gui)

- `travel_planner_window` (CTravelPlannerWindow, `middle`), opened when the player's character sets out: from the
  walk save, the decision Visit a Silk Road Market (F9), its choice Bazaar of Tabriz, then the event's two options
  ("The Silk Road Awaits!", "What riches will I find?"). The first time on a profile a tutorial lesson comes over it
  ("Skip Lesson"); not again after.
- Its `header` is inside `window_content` (not the window's child), and its `button_close` has an empty tooltip:
  nothing names it.
- `window_content`'s boxes: the destination (with Change Destination), `entourage_tutorial_uses_this` (the count
  opens the entourage list), the caravan master's slot (a button whose tooltip is "Appoint Caravan Master"),
  `travel_options_tutorial_uses_this` with `travel_options` (each slot a widget of a wordless button and a caption,
  "Select Travel Option"; a chosen one a box of the picture's button, the option's name and cost as texts, and a
  wordless remove button with its own tooltip), `speed_safety_tutorial_uses_this` (the speed and safety numbers, each
  named by its picture's tooltip; the dangers on the route one row per level); `bottom_right_area` (the estimated
  arrival, `travel_cost`, Start Traveling).
- Select Travel Option opens `travel_option_selection_window` in `middle` over it (each option a row with its cost,
  read well by the fallback; Enter picks it and leaves it open; Escape back to the planner).

## The dynasty tree (LIVE 2026-12-21, Mac, the walk save; game/gui/window_dynasty_tree.gui)

- `dynasty_tree_view` (CDynastyTreeView, `middle`), from the house window's Dynasty tab, Open Dynasty Tree. Left:
  `dynasty_zoom_area` > `dynasty_tree` (a dynamicgridbox of trees); right: an unnamed box with the dynasty's coat of
  arms, its name (DYNASTY_VIEW_INFO_TITLE, the window's only heading), `dynasty_prestige`, `total_members`, Close,
  `current_level`, Pan to Dynasty Head, Beautify Deceased and a mouse hint.
- Each person is a `dynasty_tree_item`: `dynasty_tree_item_line_area` > container > `character_container` (the
  portrait box, `title` with the titled first name, `coa_dynasty_small` for one of another dynasty,
  `coa_house_small` for a cadet branch's founder, `show_hide` while they have children in the dynasty: tooltip
  "Hide Children" or "Show Children", DYNASTY_VIEW_CHILDREN_HIDE/_SHOW); then, while the children are shown, a
  container with a dynamicgridbox of the children's items. `show_hide_parent` (or `show_hide_parent_player` for the
  dynasty head) is "Expand to parent" on the top person shown and "Hide rest of the tree" on every other.
- Built whole (every shown person has widgets) but deep: about four levels a generation. The walk save's tree
  opens from the dynasty's legendary founder (220 AD) with the line to the player shown, 57 people over thirty
  generations, the player near level 140. The mod's walks stopped at 60 and 80 levels (`game::path`, `is_widget`,
  `is_under`, the snapshot), so the fallback read fourteen generations; the guards are now `game::kMaxDepth` (512).
- The portrait's badges are in a flowcontainer beside it: the player's `button_me` is a button the game builds with
  NO NAME (tooltip CV_TT_YOU, "You"), then icons with tooltips (bastard, dynasty head "Dynasty Head", house head).
  `CDynastyTreeItem::SetupCharacterWidget` (read 2026-12-21) only registers a callback and returns true: it hides
  nothing.

## The top bar's windows without keys (read 2026-12-21; LIVE the same day, Mac, the walk save)

- gui/shortcuts.shortcuts names `activity_shortcut` (Alt+A), `government_hud` (Alt+F1) and `war_view` (Alt+W).
  Only the first is used: by hud.gui's `activity_hud_button` (`[Activity.OpenActivityView]`, shown while the player
  is in an activity). `government_hud` and `war_view` appear in no .gui file and not in the binary's strings.
- The list of activities, `activity_list_window` (`windows_layer/activity_list`), opens only from the top bar's
  `main_tabs` > `tab_activities` button (`[ToggleGameView('activity_list_window')]`). Hosting: an activity's row
  opens `activity_list_detail_host` (middle), whose Plan button opens `activity_planner` (middle): its kind, then a
  destination picked on the map (the selectable places are CActivityPlannerMapIcon, map_icon_layer.gui), then the
  rest. Escape from the planner asks to discard the plan (`basic_confirmation_popup`).
- **The planner's pages** (LIVE 2026-12-21, Mac, a feast and a pilgrimage in the walk save; probe `planner`): the
  stage, `CActivityPlanner + 0x1980` (read by `CanSelectDestination`), is 1 on the kind page (Pious or Worldly
  Pilgrimage; a feast has none and starts at 2), 2 on Destination Selection, 5 on the options. The phase being
  edited (+0x1990) is set on stages 1 and 2 alike, so only the stage says whether a place is being picked. The
  places offered are ids at +0x1948 (count +0x1954): a feast's 3 of the player's own baronies, a pilgrimage's one
  Holy Site (Canterbury). `GetDestinationTooltip`, `CanSelectDestination` and `SelectDestination` (a click on the
  map's icon) answer for any province: "You can not hold a Pilgrimage here because: ..." or "You start a
  Pilgrimage to Canterbury. ...".
- The kind chosen is shown only by a glow: two icons in the kind's entry (`special_options` > item) whose `visible`
  is `[ObjectsEqual( ActiveActivityOption.GetOption, ActivityOption.Self )]`; the button `special_option_button`
  (`ActivityPlanner.SelectOption`) has no state of its own. That expression in the button's contexts
  (`evaluate_in`) gives 1 for the chosen kind and 0 for the other (LIVE). Pious is chosen when the page opens.
- After a pick the options page comes while the place's parts are still shown for some frames: the help text
  `location_selection_guide` fades out (its header's Close), and, the first time after a load, the option editor
  `editing_option` (`IsEditingOption`, its own Close) stays open a few frames; the options page's widgets are
  rebuilt as they go (LIVE: focus put on its first row was lost to "Customize Route", then "Reflection").
- The government windows (`government_administration`, `government_republic`) open from buttons under
  `tab_government_administration`, shown only for those governments. The game has no window listing wars.

## A county's district panel (LIVE 2026-12-21, Mac, the walk save's Thomond; game/gui/window_county_view.gui)

- A district's slot (`widget_district_item`, `widget_district_item_draggable_slot`: a `button_standard` holding the
  tooltip, `district_item_tooltip`) has no click; the `district_button` covering it (`size = 100%`) has
  `GUIDistrictItem.OnClick`, which opens the panel. A model clicks the inner button
  (`WindowRows::press_instead`).
- The panel is `window_county_sub_window` (widgetid `district_view`, shown while
  `HoldingView.IsBuildingTracksViewShown`): an UNNAMED CPdxGuiWindow, a direct child of `holding_view`, titled by its
  own `header_text` (`HoldingView.GetTracksViewLabel`: the district's name, or "Construct New District"). The
  separate `holding_tracks_view` window stays empty. Escape closes only the panel.
- A district's page: its buildings (`building_button`, tooltips), the slots ("2/2"), Replace District
  (`replace_district`), the chosen building's level track (`current_building`, `next_building`, `track_icon`),
  its effects, the cost and time, Queue Upgrade.
- Construct New District: `potential_district_icons`, one `button_standard` per kind with datacontext
  `[GUIPotentialDistrictItem.GetDistrictType]`, onclick setting the variable `selected_potential_district`, NO text
  and a tooltip only `[InDebugMode]` (the AI's construction score); the chosen kind's detail (name, district class,
  gold and time, Construct, effects, main and potential buildings, flavour) beside it.
- Dev runs are in debug mode: buildings' tooltips there carry "DEBUG KEY" and "AI Construction Score" lines a
  player never sees.

## A widget's data contexts (read statically 2026-12-21, build/research/widget_context_expression.md; LIVE the same day, Mac)

- `CPdxGuiWidget + 0xe0` is its `SPdxGuiWidgetDataProperties*` (null when it has none); there `+0xa8` the
  `SDataContext` array, `+0xb4` its count, `+0x100` a data parent override. An `SDataContext` (0x30 bytes) is a
  variant of a const or mutable pointer or getter (index `+0x20`), the data type's index (`+0x28`), an enabled byte
  (`+0x2c`). Nothing is copied to children: the engine walks up when it evaluates, nearest of each type wins.
- `CPdxGuiDataManager::FetchWidgetAndParentContexts(widget, span)` resolves a list of wanted types for a widget;
  `PdxDataParseAndLocalize` merges the thread's current contexts (`SetCurrentContexts`, swapped and put back), so a
  bare `[DistrictType.GetName]` binds to the widget's own. The mod's `game::text::evaluate_in` does exactly that
  under the game-state lock (binding `Contexts`). LIVE: the district kinds' buttons in Construct New District each
  answered their own name.
- Use it for pictures the game names only in its data, on a widget found this render (a pointer context is as
  fresh as the widget's last update). An expression naming a context the chain lacks gives an empty text and an
  error-log line: never ask it per frame.
- **A fault inside the engine's localization leaves the current contexts set** (2026-12-21, LIVE, the game crashed):
  the fault guard jumps out past `SetCurrentContexts(previous)`, so the thread-local keeps pointing at the dead
  stack of whoever set it; the game's next localization on the main thread merges it (a mod tick faulted in
  `GetSpecialGuestNameForHost` reading 0x100000000 as a guest, and the game then crashed in
  `CActivityPlanner::RebuildCosts` > `PdxDataParseAndLocalize`). The cause was a `ctx` probe that faulted in the
  engine with its own array set. The same jump skips `CScopedGameStateLock`'s destructor, leaving the game-state
  lock held. `game::text::recover` (game/text.h) puts both right after a failed tick, and probes that call the
  engine guard themselves (`Services::guarded`). Between the game's frames the current contexts are null.

## The culture reform's pickers; the two layers of views (LIVE 2026-12-20, Mac, the walk save)

- `add_tradition_window` (window_add_tradition.gui) and `replace_pillar_window` (window_replace_pillar.gui) are in
  `windows_layer` and open beside the culture window (`middle`), not over it; the game's layer order puts `middle`
  above `windows_layer`, so the mod now orders the windows of those two layers by when they were opened. Escape in
  either closes the culture window too.
- Each card is a `widget_tradition_item` / `widget_pillar_item`: the entry (tooltip widget
  `culture_tradition_tooltip_clickable` / `culture_pillar_tooltip`, with the blockers above the description) > a vbox
  > the picture's `button_standard` (enabled only when it can be picked; `selection_glow` shown while selected), the
  `name` (on the picture for pillars), a `warning_icon` with the blockers, `cost` and `time` (each with a breakdown
  tooltip). Traditions: one `vbox_traditions_list` per category (`realm`, `combat`, `societal`, `ritual`,
  `regional`) with a fixedgridbox of two columns; pillars: a flow container. Below: `cost` (the total, once one is
  selected), `decline_button`, `done`.
