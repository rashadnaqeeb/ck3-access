# CK3 Access — screen-reader accessibility mod for Crusader Kings III

A native mod loaded into the game process that reads the engine's own interface objects and speaks them. Developed on
the Mac, because the Mac build of the game carries the real name of every function; shipped for Windows as well,
because that is where the players are. Three sibling mods are the references, and the user has both outside authors'
permission to reuse their code (keep their licence notices with anything copied):

- Grimdark (`../gdaccess`, Austin Hicks): how this project is organised and how an agent works on it alone (one
  dev-loop client, facts and traps in this file, a dated devlog, an engine-free core with unit tests, commit each
  finished change). Its `src/core` is the wotr-access UI model already in C++.
- wotr-access (`../wotr-access`, Bradley Renshaw): the UI standard. Screens, the navigation graph, announcements,
  input, deferred localized messages, the hot-reload split and the dev server all follow it.
- Hades 2 Access (`../hades2`, the user's): the closest in mechanics (native, Mac and Windows, loader plus
  reloadable core) and the model for translating the mod's strings.

Dated history is in `docs/devlog.md`. **Append new dated notes there, not here**; add to this file only a durable
fact, rule or trap. Evidence for the game facts below is in `docs/re_mac_binary.md`.

## Game facts (Mac build 1.21.0; read statically, and where marked LIVE confirmed in the running game 2026-11-18)

- Crusader Kings III 1.21.0 "Florin", Steam app 1158310, build id 26622941. Install:
  `~/Library/Application Support/Steam/steamapps/common/Crusader Kings III`. `uv run tools/gamepath.py` prints the
  install, the binary and the build's identity. Paradox ships its source revisions beside the game (`titus_rev.txt`,
  `clausewitz_rev.txt`; "titus" is CK3): equal revisions on two platforms mean the same source.
- The executable is `binaries/ck3.app/Contents/MacOS/ck3`, a 904 MB universal Mach-O (x86_64 + arm64). This Mac runs
  the arm64 slice (UUID AAE77BB2-99BF-3496-B8B9-F3FE260CC8C0, the value a version gate should compare).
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
  ordinary button's (`game::pressed_in` reads both), and the plain push button, which has no such state.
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
- The game's language (read statically 2026-11-18, not yet seen live): the C function `LocalizeGetCurrentLanguage`
  (symbol `_LocalizeGetCurrentLanguage`, 13 instructions, no side effects) returns the current language as a C
  string from `CLocalizationManager::_pInstance`, or null before the manager exists. Whether the string is
  `l_english` or `english` is not known yet; the core accepts both. `CSystemSettings::GetLanguage()` and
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

## Mac and Windows (`docs/platforms.md`)

- Same source, same classes, same strings, same SDL input path. Different C++ library and ABI: strings are 24 bytes
  on Mac and 32 on Windows, vtables are ordered by different rules, so **member offsets and vtable indices differ
  between the platforms and a Windows number is never derived from a Mac number by arithmetic**.
- Code is written against names. A resolved location (address, member offset, vtable index) lives in one binding
  table per platform, never as a bare number in logic. On the Mac the table fills itself at start from the loaded
  image's symbol table; on Windows it ships with the mod, one row set per supported game build, behind a version
  gate that turns the mod off on an unknown build.
- Windows has RTTI class names only. Its table is found with the Mac as the guide: vtable walks side by side,
  functions located by the strings they mention, offsets read from a matched function, constructors.
- The Windows 1.21.0 `ck3.exe` is at `build/windows/` (copied from the VM, read-only; same source revisions and
  checksum as the Mac install). First results, read from the exe, never run: past the destructor a Windows vtable
  slot i is Mac slot i + 1 (`CPdxGuiWidget` 71 slots against 72); `GetText` is Windows slot 74 and the text is at
  +0x450; the widget name is at +0x1b8. `uv run tools/win_vtable.py CLASS` prints the two tables side by side.
- The Windows prototype of June 2026 (proxy `version.dll`, `Present` hook, RTTI resolver, text read live) is
  `src/win/proxy_prototype.cpp`; what it proved and its now-stale numbers are in `docs/re_windows_prototype.md`.
- Anything done on the Mac that Windows still needs goes in `docs/windows-todo.md` (create it with the first item).

## Decisions (2026-11-18)

- **Language: C++** (the user left it to Claude). Almost all of this mod's native work is calling C++ member
  functions and reading C++ strings and arrays on two C++ ABIs; Grimdark's C++ core is reusable as it stands; a
  probe and shipped code share one language. CMake and Ninja as in Grimdark, clang on the Mac ("Build and test").
- **UI: the wotr-access standard**, through its C++ form in Grimdark's `src/core`. One `Screen` per game window: an
  activity predicate polled every frame, a layer, and an immediate-mode `Build(GraphBuilder)` that declares the
  window's controls fresh from the live widgets on every render. Focus persists by two-tier `ControlId` (the widget,
  then a structural key). The key graph reconciles after each rebuild, the announcer speaks the path difference
  exactly once per focus change, typeahead is scoped to the focused Tab-stop, tables and tooltips follow its rules,
  and input goes through registered, rebindable actions in categories. A window nobody has modelled yet gets an
  honest fallback screen built from the generic walk, never silence. **wotr-access's behaviour is the spec; where
  Grimdark's core differs, wotr wins.** Grimdark's C++ is the starting code for what is identical (graph types,
  builder, key graph, announcer, type-ahead engine, screen stack). Ported from wotr directly, because Grimdark
  lacks or changed them: the tooltip document reader (Space opens the tooltip as navigable rows, links are
  followable, Escape steps back: `src/Screens/TooltipScreen.cs`, `src/UI/Tooltips/`), tables (`src/UI/GraphSheet.cs`),
  the control library (`src/UI/GraphNodes.cs`), rebindable input in categories, localized messages. Grimdark's own
  additions are NOT wanted (the user, 2026-11-18; easy to add later if asked): tooltip line stepping on
  Shift+Up/Down, Ctrl+Tab, repeating the item at a list's edge, Backslash as compare, Delete as drop. Its type-ahead
  folds accents and case for Latin only: extend it to full Unicode (Russian needs it). Summary of the standard:
  `../gdaccess/docs/design-notes-from-wotr.md`; the originals: `../wotr-access/src/Screens/Screen.cs`,
  `ScreenManager.cs`, `src/UI/Graph/`, `src/UI/GraphNavigator.cs`, `src/Input/`, `src/Message.cs`.
- **Localization: every string the mod speaks is localized, in all nine languages CK3 ships**: `l_english`,
  `l_french`, `l_german`, `l_spanish`, `l_polish`, `l_russian`, `l_simp_chinese`, `l_korean`, `l_japanese`. No
  English literal in a speech path, ever; debug output is the only exception. Speech is a deferred message (table,
  key, variables) resolved at the output boundary, as wotr-access's `Message`; flat JSON per language with English as
  the complete manifest and the fallback; the language follows the game's own setting, polled, so a mid-session
  switch applies at once. Joining and plurals go through per-language rules, never a literal ", ". Game text passes
  through untouched. Built 2026-11-18: `src/core/loc.h`, files in `locale/<language>/<table>.json`, the rules for
  whoever translates in `docs/translating.md`. **A change that adds or changes an English key translates it into
  the other eight languages in the same change** (`tools/locale_status.py` must show every language complete).

## Where things stand (2026-11-18)

- **The mod runs in the game and reads the main menu.** Loader, reloadable core, speech, the game's language, key
  ownership, the navigation graph, the tooltip reader and activation all work together in the live game, driven and
  read back through `ck3.py key` with speech muted. The user has not yet used it themselves: real key presses (as
  against keys pushed into the game's SDL queue) and the spoken output of anything but the first test line are
  UNTESTED BY A PERSON.
- Modelled: the main menu (`src/app/main_menu.cpp`), Settings (`src/app/settings.cpp`: tabs, then every
  setting of the page in one flat list, one row each with its name, kind, value and tooltip), Game Rules with its
  Save Preset window (`src/app/game_rules.cpp`: all 86 rules from the game's data), the game's small dialogs
  (`src/app/dialogs.cpp`), Load Game (`src/app/load_game.cpp`), New Game with its tutorial prompt
  (`src/app/new_game.cpp`), the DLC List (`src/app/dlc_list.cpp`), Achievements
  (`src/app/achievements.cpp`), the Encyclopedia (`src/app/encyclopedia.cpp`), Credits
  (`src/app/credits.cpp`), the Paradox Account window (`src/app/account.cpp`; only its logged-in pages seen), Host Game
  (`src/app/host_game.cpp`; never hosted), Join Game (`src/app/join_game.cpp`: the first real table,
  `core/graph_sheet.h`; never joined). Text fields can be typed into (`src/app/text_entry.h`). Everything else gets the honest
  fallback (`src/app/surface_screen.h`): each of the game's windows is its own screen listing every control and
  text in the game's order; everything else on screen is one screen with a Tab-stop per panel. Seen live through
  the fallback: Game Rules, the loading screen, the in-game HUD.
- Check boxes, sliders and dropdowns work in every screen, the fallback included; the game's lists are scrolled to
  follow focus.
- Known rough edges of the fallback: a control whose label is a separate text is "unlabelled", a window with no
  title text has no name, and a long list shows only the rows the game has built (see "A grid builds widgets only
  for what is in view").
- Tooltips: a row's tooltip is read after the row when focus lands on it (last, after the position); Space opens
  it in the reader, where the linked words on a line can be followed, to any depth, Escape stepping back. Seen
  live for game concepts and a government type; the other tag kinds (characters, titles, faiths...) need a running
  game and are untested.
- Not done: key rebinding and its labels; the mod's own settings; anything modelled inside a running game; Windows.
- Open research: the engine's own controller navigation; on Windows, non-virtual functions and globals, and running
  anything at all.
- No translation has been heard by anyone. The project is MIT licensed (`LICENSE`; the user, 2026-11-18).
- The user's Paradox account is logged in (the first-run prompt was answered Yes on 2026-11-18, at their word).
- `docs/design-notes.md` holds the remaining design ideas; the old planning documents and roadmap were retired.

## Build and test

- `cmake -S . -B build/mac -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo` once, then
  `cmake --build build/mac --target check` builds the core and runs its tests (a few seconds). C++20, clang.
  CMake also builds the core library (`ck3access_core`); `tools/mac/build.sh` builds that, the loader and the
  probes and copies them with `locale/` into the install folder.
- `tools/mac/selftest.sh` (about 10 seconds, needs no game and speaks nothing; it refuses to run while the game is
  up, so run it BEFORE launching, and it had been failing unnoticed for a day when it was next run): the real loader and core injected
  into a stand-in program. Run it after any change to `src/mac/loader.cpp`, `src/host.h` or the core's entry points.
- `uv run tools/locale_status.py [-v]` checks the locale files and counts what each language has.
- The Windows build (MSVC) is not set up. The core uses nothing platform-specific, but that is untested there.

## The core (`src/core/`, engine-free; `src/core/README.md` lists every change from Grimdark's files)

- `graph_types.h`, `control_id.h`, `graph_builder.h`, `key_graph.h`, `graph_announcer.h`, `navigator.h`: the
  navigation graph. A screen declares its controls fresh on every render; focus persists by `ControlId`; the
  navigator announces each focus change once, from the path difference.
- `screen.h`: `Screen` (activity predicate, layer, `build`, actions, child screens) and `ScreenManager` (the stack,
  poll and diff). A removed child screen is retired until the next tick, never destroyed on the spot.
- `controls.h`: the control types and node factories (button, toggle, slider, dropdown, tab, radio option, heading,
  text, group). Use these; do not assemble a `NodeVtable` by hand for a control they cover.
- `graph_sheet.h`: tables. `overlay_screens.h`: `ChoiceScreen` (a dropdown's list) and `TooltipScreen` (the tooltip
  as a document of rows and followable links, built by the game layer as a `TooltipDoc`).
- `input.h`: named, rebindable actions in categories (Global, UI, Map, InGame, Windows), chords, typematic repeat.
- `typeahead.h`: the tiered type-ahead search and its text folding.
- `loc.h`, `message_builder.h`: the mod's words. `loc::text("key", {{"name", value}})` for speech made now,
  `loc::Message` for text stored and resolved later, `MessageBuilder` to join parts with the language's separators.
- `game_text.h`: the game's formatted text made speakable; `TOOLTIP:` tags come out as links.

## The dev loop (Mac)

- **`uv run tools/ck3.py <command>` is the one client.** `launch` (build, start unfocused and muted, wait until
  widgets exist, report the front app before and after), `status` (not running / starting / loading or stalled /
  running / CRASHED), `reload` (build, put the new core into the running game, print its status and what it said),
  `key NAME...` (press keys INSIDE the game one by one and print what the mod said after each: `up`, `enter`,
  `shift+tab`, `ctrl+down`, `a`), `type TEXT`, `nav [all]` (the screen as the mod has it: every stop with its size
  and the rows around focus; `all` for everything), `shot [NAME]` (a picture of what the game is drawing, see
  below), `core [CMD] [ARG]` (`status`, `dump`, `screens`, `loc KEY`, `fail`),
  `spoken [SINCE]` (what the mod has said, by index), `voice on|off`, `say TEXT`, `play` (start the game for the
  user: in front, with sound, speaking), `tree [all|info] [--under NAME] [--brief]` (one widget's part of the tree;
  only the widgets with a name, a text or a tooltip), `tip`, `click TARGET [--full]`,
  `probe NAME [ARG] [--here]`, `build`, `log`, `front`, `quit` (the game's own Exit button), `kill`. Run `status`
  after any call that times out, before relaunching anything.
- **A dev run is MUTED: the mod records what it would say and sends nothing to the screen reader** (the user,
  2026-11-18, after a session that talked over them). Check a change with `key` and `spoken`. Turn the voice on only
  when the user asks to listen, and off again before driving the game. `say` is always heard: use it only on request.
- **A muted core never touches the screen reader** (the user, 2026-11-18: the speech cancel "keeps interrupting
  my other work"). Until then every start of a muted core, so every `reload`, told the reader to stop speaking.
  Now Prism is loaded and the reader reached only when a line is really said aloud, and a stop is sent only while
  a line of the mod's own may still be being said (`src/mac/speech.cpp`). `core status` says "the screen reader
  is not connected" in a muted run: that is the proof, look for it. Keep it so: nothing at start-up, on stop or on
  mute may call into Prism.
- **After a `reload`, check that `core status` still says MUTED** when the game was started with `play`. A reload
  starts the core afresh; on 2026-11-18 one came back speaking and talked over the user. `voice off` now marks the
  process muted so the next core keeps it; `ck3.py probe env CK3ACCESS_MUTE=1` sets the mark by hand.
- **Look at the screen** (the user, 2026-11-18: "you don't have to picture and can see"). `ck3.py shot` has the
  game save its own frame (its screenshot function, queued on its render thread: no focus, no macOS permission, works
  in the background) and prints the picture's path; Read it. Do this when starting on a screen, and again when it is
  modelled, and compare: what is large and first on screen should be first in the row, what the eye groups should
  be a group, nothing visible should be missing, nothing invisible read. The widget tree's order is not the
  layout's (a bookmark character's widgets come title, difficulty, name, dynasty; the banner shows the name large
  and the title small beneath). Describe a picture to the user in words; never show it.
- Use `ck3.py nav`, not `core nav`: Game Rules alone is 100 rows.
- **The build check.** The core's first log line (and `core status`) is the game's build: version, the program
  file's UUID, the two source revisions. A UUID that is not in `kVerified` (`src/mac/game_build.cpp`) turns the mod
  OFF with one spoken line: no keys taken, no memory read. After a game patch: `sym.py dump`, `disasm_all.py`,
  `bindings.py`, re-check every offset in `src/game/gui.cpp` and `rules.cpp` against its function, drive the
  modelled screens, and only then add the new UUID. `CK3ACCESS_ANY_BUILD=1` in the game's environment runs the mod
  on an unverified build, for that research only; `CK3ACCESS_TEST_UNKNOWN_BUILD=1` pretends the build is unknown.
- `core status` shows what the mod costs per frame ("tick cost"). Look at it with a new screen open, and with its
  longest list: under half a millisecond is normal; the Encyclopedia's All Pages (5,801 rows) is 1.5 ms.
- `reload` prints the compiler's errors and "BUILD FAILED: nothing was reloaded" when the build fails. Read its
  output whole before believing anything measured after it.
- A search typed with `core type` stays active: `Space` is then a search character, not the tooltip key. Press
  `escape` ("Search cleared") first.
- **Read what is focused before pressing Enter, Left or Right.** `key` prints the row each press landed on; a blind
  Enter on the main menu's "Start" began a new game on 2026-11-18, and a Left meant for a section header changed a
  slider. Do not chain a key after one whose result decides whether it is safe. On Join Game, Enter on ANY cell
  of the list joins a stranger's game, and Host Game's last button puts a game online under the player's
  account: read the list with arrows only and leave those buttons alone unless the user asks. Leave the user's settings as they
  were: Discard Changes, or step back, before closing Settings.
- **Hot reload is the normal way to work.** The loader (`libck3access_loader.dylib`) is injected once and stays; the
  core (`libck3access_core.dylib`, everything the mod does) is replaced by `ck3.py reload` in about a second while
  the game stays where it is. Only a change to the loader itself, or to `src/host.h`, needs a relaunch. The core
  must undo everything it installed in the game in `ck3a_stop` (threads ended and joined, filters removed), and
  never from a static destructor. A fault or an exception in the core's tick turns the core off until the next
  reload, the loader calls its `ck3a_stop` at once (so its key filter does not outlive it), and the game lives on.
  A screen whose `build` throws only loses that screen for that render (the navigator logs it once).
- Underneath: `tools/mac/build.sh [probe ...]` builds into `~/Library/Application Support/CK3Access/dev` (the loader
  is skipped while the game runs), and `tools/mac/run.sh [game options]` starts the game directly with the loader
  injected, muted (FMOD's "no sound" output) and with the app's self-activation refused. On 2026-11-18 it reached
  the main menu in well under a minute.
- The server: `curl 'http://127.0.0.1:8772/health'` (never touches the main thread), `/sym?name=<mangled>`,
  `/core?cmd=<command>[&arg=...]`, `/reload`, `/probe?name=<probe>[&arg=...][&thread=here]`.
- Probes (`probes/`, research tools): one .cpp exporting `probe_run` (`src/host.h`), run once on the game's main
  thread under the fault guard (a bad pointer comes back as "FAULTED", the game lives). So far: `hello`, `tree`
  (`arg=all`, `arg=info`), `text`, `tip`, `sdl` (`arg=esc` pushes Escape), `speak`, `click` (`arg=name`,
  `name@ancestor`, `text=Label`, prefix `full:` for press and release events), `gfx` (what draws the widget whose text is ARG, and the bytes where button states live), `rules` (the Game Rules window's data; `next:N` / `prev:N` press a rule's arrow), `tok` (the lexer's number for a .gui word, the number a `SetProperty` compares against), `helper` (the tag tooltip widgets the game keeps until exit; reads only, works with `--here` in a hung process), `env` (reads or sets a variable
  of the game process), `ctl` (every check box, slider and
  dropdown with its state; `diff:LABEL` compares sibling buttons byte by byte; `expand:N`, `inc:N`, `dec:N`,
  `check:N`, `scroll:N` call the engine on the Nth one), `tag` (lists the texts on screen that carry a link;
  `arg=GAME_CONCEPT,culture` resolves one and prints the tooltip). A fact found with a probe moves into the core's game
  binding when the mod starts to depend on it.
- `sample ck3 2 -file out.txt` gives every thread's stack with real function names.
- Logs: the loader's `loader.log` (the core logs there too) and the game's output `game.out` in the install folder;
  the game's own under the user folder's `logs/`.

## The mod's own code outside the core

- `src/host.h`: what the loader gives the core and the probes. `src/mac/loader.cpp`: the loader.
- `src/game/gui.h`: the game's widgets behind names (the ONLY file that knows offsets and engine functions; the
  layout table in `gui.cpp` is Mac arm64 1.21.0). `src/game/scan.h`: surfaces and their rows, generically.
  `src/game/keys.h`: the SDL event filter, key ownership, keys handed back to the game, dev key pushes.
- `src/app/core.cpp`: the four entry points and the dev commands. `src/app/app.cpp`: the per-frame order (keys,
  surfaces, screens, input, type-ahead) and the default key bindings. `src/app/speech.h` with `src/mac/speech.cpp`.
- `src/app/item_nodes.h`: scan rows to graph nodes (click, tooltip on Space, names from tooltips).
  `src/app/surface_screen.h`: the fallback. `src/app/main_menu.cpp`: the first modelled screen, and the pattern
  for the next: claim the surface, find rows by the .gui names in their paths, never by position.
- `src/app/settings.cpp`: the second modelled screen, and the pattern for a window whose rows the game lays out
  as separate widgets: walk the widgets by the .gui names, make each row with `game::describe` and
  `ItemNodes::node`, and pass what belongs to the row but lives elsewhere (the title's tooltip, the value text) as
  `RowExtras`. `src/app/dropdown_list.h`: the open, wait, list, pick sequence for a game dropdown.
- `src/app/join_game.cpp`: the pattern for a TABLE (rows with the same columns under headings): a `GraphSheet`,
  the row's button as the primary cell carrying the row's readout as extra parts, the other cells as texts, the
  headings from the game's own column buttons.
- `src/app/game_rules.cpp`: the third, and the pattern for a list the game does not build whole: rows made from
  the game's data (`src/game/rules.h`, the second file that knows offsets), identified by a key and no widget, with
  a `follow_...` function `app.cpp` calls to scroll the game's list. `src/app/dialogs.cpp`: one screen class for
  every small dialog. `src/app/text_entry.h`: typing into a game text field (the field gets the game's focus and
  the keys; the mod echoes what changed and keeps only Enter, Escape and Tab, which end it).
- What a node SAYS must be read from the game when it is said, not captured when the node is built: the navigator
  speaks a control's state from the render made BEFORE the key acted.
- Two kinds of pointer (`src/game/gui.cpp`). A widget reached THIS tick by walking down from the root is read
  directly (`live_class`, `live_string`: a guarded read is a system call, and one per widget was 9% of the main
  thread). A pointer kept from an earlier frame (inside a node's lambda) goes through `game::is_widget` first,
  which is the guarded check. Never use a kept pointer without it.
- A new modelled screen: `ck3.py shot` first (Conventions, "A screen is modelled from a picture of it"); then one
  .cpp in `src/app/` with its own register function, called from `register_screens`
  (`src/app/screens.cpp`), driven with `ck3.py key` and read back; `ck3.py nav` prints the screen as the mod
  sees it, `core dump` what the scan sees, `core screens` the
  stack.

## Tools (Python: `uv run tools/<script>.py`; the root `pyproject.toml` declares capstone, numpy, pefile)

- `tools/gamepath.py`: finds the install through Steam's library files (`CK3ACCESS_GAME_DIR` overrides); prints the
  build's identity.
- `tools/sym.py dump`: writes the symbol table as text to `build/symbols/` (about 8 seconds, 670 MB; **rerun after
  every game patch**, the other tools warn when the binary is newer than the dump). `sym.py find REGEX [-t tT] [-c]`
  searches demangled names; `sym.py class NAME` lists a class's vtable and member functions; `sym.py src REGEX` lists
  functions by source file or library. The `.tsv` files are plain text: Grep works on them directly.
  `sym.py find -i` ignores case; `sym.py mangled NAME` prints the mangled names the binding asks the loader for.
- `tools/disasm.py NAME|0xADDR`: one function, **always whole and nothing after it**, with calls, branches, string
  literals and data references annotated. Its `entry:` line says which argument registers the function reads before
  writing them, followed through tail calls, and shouts when it reads x8 (it returns an object through the caller's
  buffer). The name must match one function; parameters disambiguate overloads.
- `tools/disasm_all.py`: every function of the game (599,366) written that way into `build/disasm/arm64/`, one `.s`
  file per source file of the game at its own path, in 22 seconds on this Mac (1.6 GB; **rerun after a game patch**,
  after `sym.py dump`). Read functions there with Read, search all of them with Grep (who writes `#0x418]`, who
  calls `SetFocus`); `disasm.py --where NAME` gives file and line.
- `tools/bindings.py [PATH]`: every name of the game the mod's source asks for, with what it is and, for a function,
  its `entry:` line. Run it after adding a binding and after a game patch.
- `tools/gui.py`: the game's interface files and words: `find NAME`, `outline FILE [FROM TO]` (the lines that say
  what a window is made of), `block FILE LINE` (one widget, complete), `type NAME` (a .gui type's definition),
  `loc KEY [--all]`, `text WORDS` (keys by what they say).
- `tools/vtable.py CLASS [filter]`: the virtual table slot by slot with function names and the byte offset a call
  site uses.
- `tools/xref.py NAME`: every direct call or jump to a function and every vtable slot holding it.
- `tools/macho.py`: the Mach-O reader the others share (slices, symbols in file order, stubs, chained fixups).
- Windows side: `tools/win_vtable.py CLASS [filter]` walks a class's Windows vtable beside the Mac one (slot, size,
  trivial shape, Mac name) and flags disagreements; `tools/win_rtti_dump.py build/windows/ck3.exe` lists every class
  and vtable from RTTI into `build/windows/rtti-map.txt` (rerun 2026-11-18; it caps method counts at 64). From the
  exploratory phase and not rerun: `tools/win_disasm.py` (its hardcoded vtable RVAs are the June 2026 build's),
  `tools/win/build-proxy.sh` and `deploy-proxy.sh` (Git Bash on Windows).
- All tool addresses are the file's preferred addresses (image base 0x100000000); at run time add the image slide.

## Traps and lessons

- A core that stops being ticked must be STOPPED, and one that could not be stopped must never be unloaded: its key
  filter would be a call into freed memory, and unloading runs its static destructors while its threads still run
  (the loader now stops a failed core itself; `tools/mac/selftest.sh` fails a core on purpose to check it).
- **No static object in the core may have a destructor that matters.** Static destructors run when the game exits
  and when the library is unloaded, with the core possibly still running. A `std::thread` that is still running
  when destroyed terminates the process: the game aborted on every quit, and once on a reload, until the speech
  thread became a heap pointer (2026-11-18; the self-test now quits its stand-in with the core loaded). Teardown
  belongs in `ck3a_stop`, and anything `ck3a_stop` may not get to run for must be safe to abandon.
- Speech traffic may matter to the screen reader: it logged a crash of its own (a stack overflow in its callback
  code) at 11:56 on 2026-11-18, during unmuted reloads and rapid interrupting lines. Cause not established. One more
  reason dev runs are muted.

- **The game hangs on exit once a linked word's tooltip exists, and the mod prevents it** (LIVE 2026-11-18). The
  game keeps tag tooltip widgets in a global (`(anonymous namespace)::TooltipHelper`,
  source/interface/tag_tooltip_callbacks.cpp); its shutdown destroys them with the interface, and at process exit
  the global's destructor destroys them again, faults, and the game's own crash handler never returns: no window,
  a live process, Steam still showing the game as running. The widget is alive all through play
  (`probes/helper.cpp`), so this is the game's doing whoever made the tooltip; the mod makes one whenever a link
  is followed. The core has the loader clear the global's data pointer at exit, after shutdown and before the
  destructors (`Services::zero_at_exit`, registered with `atexit` in mid-run so it runs first; `src/game/gui.cpp`).
  A game that is still running 15 s after Exit to Desktop is a bug to look at (`sample ck3 2`), never just "slow":
  `ck3.py quit` now says so and saves a sample before it kills.
- Identical functions are folded into one address: a body that only returns carries 41,438 names. A name does not
  identify a folded address, a hook there hits every one of them, and callers listed for it are callers of all.
- Pointers stored in the file (vtables, the GOT) are chained-fixup encoded, not addresses. Use `vtable.py` or
  `macho.MachO.pointer`.
- Xcode's `llvm-objdump` on the universal binary takes minutes and ignored its address-range options. Use
  `tools/disasm.py`.
- Never name a tool after a standard-library module (`dis.py` shadows Python's `dis`).
- With `DYLD_INSERT_LIBRARIES` the game is NOT dyld image 0 (the inserted library is): find the image whose type is
  `MH_EXECUTE`. An `__attribute__((constructor))` ran before the same file's C++ globals were initialized, which then
  wiped what it stored: start from a static object defined last in the file.
- `nohup` and `env` are system binaries and dyld strips `DYLD_*` variables from them: put the variable directly on
  the game's command. The process is named `ck3` (`pgrep -x ck3`); its command line is `./ck3`, so matching a path
  finds nothing.
- A plainly launched game activates itself and takes keyboard focus (SDL calls `activateIgnoringOtherApps:` and
  activates the Dock first). `run.sh` refuses those calls in-process; `SDL_MAC_BACKGROUND_APP` alone did not help.
- Nothing the game loads may live under `~/Documents`: macOS privacy protection made dyld abort Hades II's launch.
  This repo is under Documents, so a deploy step must copy to `~/Library/Application Support/`.
- A `NAME=value %command%` Steam launch option fails ("OS Error 260"); Hades 2 Access uses a small launcher app as
  the first word instead.
- From the sibling mods, to carry in from day one: never hold a game pointer or a graph node across frames (hold an
  identity and re-find it); never tear down from a library destructor; a crashed game can look alive (CK3 has its
  own crash reporter process, and the mod must not load into it); load and call Prism from one speech thread.
- The June 2026 Windows numbers (+0x390 text, the vtable RVAs) are for an older build. Do not use them.

## Rules (carried from the exploratory phase and the sibling mods)

- Read the game live; never cache its state. Reading is the default; a call into the engine is a deliberate, named
  choice, made on the game's thread.
- **Read the whole function before calling it or taking an offset from it** (the user, 2026-11-18: "always fully
  read a disassembled function rather than guessing"). Every line, and the functions it tail-calls. Before a call,
  settle and write down beside the binding: is it static or a member (does it use x0 as `this`); how many
  arguments and in which registers; what it returns and how (a struct or a class by value comes back through a
  buffer the CALLER passes in x8: declare the function pointer as returning such a type); what it writes; which
  thread it expects. A mangled name does not say static from member, and a demangled one does not show a return
  type. On 2026-11-18 a function read by its first five lines was called as a member returning nothing: it was
  static and returned a counted pointer, wrote through a stale x8, and faulted in the game. The same day a 30-line
  look at another function ran past its end into the next one and was read as one. `disasm.py` now prints exactly
  one function and warns about x8; the full dump makes reading the callees free. Guessing is not cheaper.
- Activate things through the game's own handlers, so their sounds and checks run. **No synthesized input to the
  real desktop and no focus stealing: the user is blind and their screen reader lives there.**
- Never speak data read through a location that failed its check. An unknown game build means the mod is off, with
  one spoken line saying so.
- Hook as lightly as possible: call or read, then replace a pointer the engine calls through, then patch code only
  as a last resort.
- **Small groups are flat, not trees** (the user, 2026-11-18, on Settings): a heading over a few rows is a context
  (read on crossing into the group) and a region (`Ctrl+Up` / `Ctrl+Down` jump between headings), not a node to
  expand. wotr-access's collapsible sections are for its long ones; here they made the player open a tree to find
  one setting. Copy a wotr screen's behaviour only after weighing whether this game's content fits it.
- **The mod scrolls for the player** (the user, 2026-11-18): a list is scrolled by moving through it, never by a
  scroll button the player has to find and press. Scroll bars and their arrows are not rows
  (`game::scroll_into_view` follows focus from `app.cpp`); a new screen must keep to this.
- One speech chokepoint; messages are composed through one builder; speech does not interrupt except on focus moves
  and immediate key feedback.
- Never ship anything derived from Paradox's files (symbol dumps, RTTI maps, parsed .gui data): generate it on the
  machine that has the game. `build/` is gitignored for that reason.
- **Who owns the game.** Claude does not launch, quit or send input to the game unless the user has said so for the
  current stretch of work. The user may be at the keyboard, and a launch costs minutes.

## Conventions

- **Commit each finished change on main without asking** (the user tests in batches and reports back). An untested
  change is still committed, and both the commit and the report say it is untested. Never push or publish without
  being asked.
- A change is finished when the engine-free tests pass and, for anything touching the game, it was driven through
  the dev loop and the spoken result read back. What could not be verified is stated, not implied.
- **A screen is modelled from a picture of it and finished against a picture of it** (the user, 2026-11-18).
  Starting on a screen: `ck3.py shot`, look, and write down what the picture shows (what is there, how it is
  grouped, what is prominent, what is selected) before reading the widget tree or the .gui file; then `tree`, then
  `tools/gui.py`. Finishing: another `shot` in each state the screen has (each tab, a row selected, a list open)
  beside `ck3.py nav all`, checked row by row: every visible thing is read, nothing hidden is, the order and the
  grouping are the picture's, the values and states are the picture's. The devlog entry says which states were
  compared. Pictures stay out of the repo (`shots/` is in the dev folder).

- Every player-facing KEY goes in README.md in the same change that adds or rebinds it.
- Nothing engine-free goes untested: a change to `src/core/` comes with its test in `tests/`, and
  `cmake --build build/mac --target check` passes before the commit. Copied or ported code keeps its origin noted
  (`third_party/README.md`, `src/core/README.md`), and a change away from Grimdark's file is added to that list.
- CHANGES.md is the player-facing changelog: each player-visible change gets a `- ` bullet under `# Unreleased` at
  the top, in plain player language, keys in backticks; a release renames the heading to `# <version> (<date>)`.
- Record every live experiment's result, pass or fail, in `docs/devlog.md` with its date.
- A fact goes in with the function or file it was read from and whether it was seen live; "read statically" and
  "verified in the running game" are different claims.
- Windows paths such as `C:\Users\rashadnaqeeb\Documents` in this repo are `~/Documents` on the Mac (a Windows 11
  VM shares the folder). Only the `parallels` skill may touch that VM, and only when the user has asked in the
  current conversation.
