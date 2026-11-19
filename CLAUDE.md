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
fact, rule or trap. Facts about the game go in `docs/game-facts.md`; their evidence is in `docs/re_mac_binary.md`.

## Game facts: `docs/game-facts.md`

Everything known about the game's insides lives there, not here (it was 150 lines of this file): how the interface
is built (the context, layers, widgets, the .gui files, data binding), text and its formatting, tooltips and tag
links, focus and text fields, input through SDL, grids that build only what is in view, the front end's windows,
localization, and how game state is locked between the simulation and the interface. **Read it before touching
`src/game` or modelling a screen, and add to it** (with the function or file a fact was read from and whether it
was seen live). The three facts that bite most often:

- A `fixedgridbox` builds widgets only for the entries in view (8 of Game Rules' 86): such a list is read from the
  game's data, not from widgets. A `dynamicgridbox` builds them all (the Encyclopedia has 5,801).
- The widget tree's order is not the layout's, and a control's label is often a separate text beside it.
- The game shows a click's effect a frame later: what a node says is read when it is said, never captured.

## Mac and Windows (`docs/platforms.md`)

- Same source, same classes, same strings, same SDL input path. Different C++ library and ABI: strings are 24 bytes
  on Mac and 32 on Windows, vtables are ordered by different rules, so **member offsets and vtable indices differ
  between the platforms and a Windows number is never derived from a Mac number by arithmetic**.
- Code is written against names. A resolved location (address, member offset, vtable index) lives in one binding
  table per platform, never as a bare number in logic: **`src/game/binding.h` declares the table, and
  `src/mac/game_binding.cpp` is the ONLY file with a symbol spelling, an offset, the layout of the game's string or
  the compiler's dynamic cast** (since 2026-11-18; before that they sat in `src/game/gui.cpp` and `rules.cpp`). On
  the Mac functions resolve by name at start; on Windows the table will ship with the mod, one row set per
  supported game build, behind a version gate that turns the mod off on an unknown build. Something new the mod
  needs from the game: a field in `binding.h`, a line in the Mac file (an offset with the function it was read
  from, in the format `tools/layout_check.py` reads), and an item in `docs/windows-todo.md`.
- **Windows runs (since 2026-11-18).** The loader (`src/win/loader.cpp`), the core and the whole binding
  (`src/win/game_binding.cpp`, the rows of ONE build, the current one) build with clang-cl in the VM and run in
  the game there: the mod reads and operates the main menu and hands its lines to NVDA. What is still open is
  `docs/windows-todo.md`: read it before Windows work.
- **Getting in on Windows: the loader beside `ck3.exe` as a stand-in `winmm.dll`** (`tools/win/build.ps1 -Proxy`;
  `src/win/proxy_exports.h`), LIVE 2026-11-19. Not `version.dll`: Windows' own compatibility database names
  `ck3.exe`, and the layer it applies (AcGenral.dll) loads System32's version.dll before the game's imports are
  resolved (found by listing the process's library loads in order, with the debug API). A dev run uses
  `ck3access_launch.exe` and leaves the game's folder alone.
- **A Windows game patch: `vmps tools/win/copy_exe.ps1`** (the new exe, to `build/windows-new/`), **then
  `uv run tools/win_rows.py port build/windows-new/ck3.exe --write`** (it rewrites the rows and files the
  folders itself: the old build's is moved to `build/windows-<its Steam build>/`, never deleted), then the row
  check, a build, and the regression walk (`docs/platforms.md`, "Game patches"; done for real on 2026-11-19). Every row
  of the Windows file says where its number was read from as `@0xADDRESS` of a function: keep that up, it is
  what `win_rows.py` checks an offset against and carries a global over by.
- Windows has RTTI class names only, and CLASSES need no table there: an object's class is read from its vtable's
  type information by name (`loader::vtable_name`, `binding::is_a`). Functions and members are rows, each found
  with the Mac as the guide and each saying how: the strings a function mentions, vtable walks side by side,
  calls from an already matched function, offsets read from a matched function's code. `tools/win_find.py` does
  the Windows side (`str`, `ref`, `fn`, `bytes`, `vt`, `name`); `tools/win_vtable.py` the side-by-side walk.
- **Some of the Mac's functions do not exist on Windows**: MSVC inlined them (`SetFocus`, `LocalizeStringView`,
  `LocalizeGetCurrentLanguage`, `CallTagTooltipCallbacks`, the application and game-rules getters). The Windows
  binding then does what their callers do, from the same members, in a function of its own. Expect this for any
  small function. Two more differences that are code and not numbers: an event class can be laid out differently
  (`binding::make_tooltip_event`), and a MEMBER function returning a class takes `this` in rcx and the result's
  room in rdx, the reverse of what a pointer to a free function would pass: call it through a wrapper, and give a
  string it returns back to the game's own string destructor.
- Finding forty things in the Windows exe took four sub-agents twelve minutes in parallel from one written brief
  (static analysis only; the brief is the method in docs/platforms.md plus what was already known). Do that
  again for the next batch; check every result live, a wrong address is called inside the game.
- The Windows `ck3.exe` of the CURRENT build is at `build/windows/` (copied from the VM, read-only), with the names
  found in it (`names.tsv`); earlier builds, each with its exe, its names and the notes of how things were found
  in it, are `build/windows-<steam build>/`. First results, read from the exe, never run: past the destructor a Windows vtable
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

## Where things stand (2026-11-19)

- **The game was patched on 2026-11-19** (Steam build 26622941 to 26757580, both still "1.21.0"; new source
  revisions), and the mod was carried to the new build on both machines the same day: the regression walk
  matches the old build's readings on each, but for what the patch itself changed (the multiplayer checksum,
  one Encyclopedia entry). The Mac verifies both builds; the Windows rows are the new build's only.
- **Before going in-game: the review of 2026-11-18** (devlog, "The review") fixed what was structurally weak, and
  left three things that only the user or a Windows session can do: nobody has LISTENED to the mod (every screen
  was checked by text and picture), nothing has run on Windows, and the translations are unreviewed.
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
- **DLC and other mods** (the user, 2026-11-19: the mod "cannot ruin" playing with Workshop mods, and must work
  with any combination of DLC). The mod ships no game file (no .gui, no script, no localization), so it cannot
  conflict with a mod's files or change the checksum; what a DLC or a mod changes is what is on screen, which is
  read live. So: a screen is modelled on the WINDOW (which every DLC and most mods reuse with other data), a part
  only some DLC or mod has is never a `need`, and a window a mod rebuilt costs its model and gets the fallback.
  Checked with every DLC on (23) and every DLC off on the main menu's screens: all read by their own models.
  One Workshop mod tried on the menus (VIET Events: six more game rules, two more concepts, every screen still
  on its own model). NOT CHECKED: a mod that changes the interface's own files, and anything in-game.
- Not done: key rebinding and its labels; the mod's own settings; anything modelled inside a running game.
- Windows: runs in the VM, main menu read and operated, lines taken by NVDA but heard by nobody, gets in as a
  stand-in winmm.dll, no installer yet (`docs/windows-todo.md`).
- Open research: the engine's own controller navigation.
- No translation has been heard by anyone. The project is MIT licensed (`LICENSE`; the user, 2026-11-18).
- The user's Paradox account is logged in (the first-run prompt was answered Yes on 2026-11-18, at their word).
- `docs/design-notes.md` holds the remaining design ideas; the old planning documents and roadmap were retired.

## Build and test

- `cmake -S . -B build/mac -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo` once, then
  `cmake --build build/mac --target check` builds the core and runs its tests (a few seconds). C++20, clang.
  CMake also builds the core library (`ck3access_core`); `tools/mac/build.sh` builds that, the loader and the
  probes and copies them with `locale/` into the install folder.
- **`tools/check.sh` runs every automatic check in one command; run it before a commit that touches code.** The
  unit tests, a warning-free build of the core, the languages, every name asked of the game (`bindings.py`), every
  offset against its function (`layout_check.py`), and then the self-test when the game is down or the regression
  walk when it is up. It says which of the last two it skipped.
- `tools/mac/selftest.sh` (about 20 seconds, needs no game and speaks nothing; it refuses to run while the game is
  up, and it once failed unnoticed for a day because of that): the real loader and core injected into a stand-in
  program: start, tick, reload, a failing core restarted, the loader giving up, the dev server refusing a request
  without its header and staying off in a player's run, a clean exit. Run it after any change to
  `src/mac/loader.cpp`, `src/host.h` or the core's entry points.
- **`uv run tools/walk.py` is the regression check for screens** (30 seconds; the game running, muted, at the main
  menu). It opens every modelled screen of the main menu, takes the mod's reading of each (`core nav contexts`:
  stops, what each row is under, regions, every row as spoken) and compares it with the reading recorded before
  (`walk.py record`; kept in the dev folder's `walk/`, never in the repo: it is the game's text and this machine's
  saves). Run it after any change to shared code (`src/game`, `item_nodes`, `modelled_screen`, the core); on its
  first day it caught a caption rule that renamed Join Game's search field. A deliberate change to a screen is
  followed by `walk.py record`, after reading the diff. The multiplayer checksum (on four screens, new with every
  game patch) is left out of the comparison. A new modelled screen gets a line in its `SCREENS`. It
  presses Enter only on a row it has just read back, and reads the main menu last (the game stops suggesting an
  achievement once the multiplayer screens have been open).
- `uv run tools/locale_status.py [-v]` checks the locale files and counts what each language has.
- Windows: `vmps tools/win/build.ps1` (clang-cl for x64, CMake and Ninja inside the VM). The unit tests are not
  built there yet. `vmps tools/win/selftest.ps1` is the self-test's twin there (25 checks, a minute, no game, no
  speech): run it after a change to `src/win/loader.cpp` or `src/loader/shared.cpp`.
- `uv run tools/win_rows.py` checks every row of the Windows binding against `build/windows/ck3.exe` on the Mac,
  with no VM (`tools/check.sh` runs it when that exe is there).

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

- **`uv run tools/ck3.py --win <command>` is the same client for the game in the "Windows 11" VM** (`launch`,
  `status`, `reload`, `core`, `spoken`, `nav`, `key`, `type`, `kill`, `log`, `health`), and
  `uv run tools/walk.py --win` the regression walk there. ONLY when the user has asked for the VM. Before the
  first launch: `vmps tools/win/volume.ps1 mute` (the VM's sound comes out of the Mac, and a screen reader runs
  in it; unmute when done, it was unmuted). The Windows game takes three to five minutes to reach its menu in the
  VM and draws about 10 frames a second there (the mod is called once a frame), so everything is slower; `prlctl` loses an answer now and then and
  the client asks again (requests carry an id; the server never runs one twice). `tools/win/build.ps1` builds
  (in the VM, on its own disk) and `tools/win/run.ps1` starts the game through `ck3access_launch.exe` with
  `-dx11` (`-Voice`: the mod speaking to the reader there, the game silent; `-Direct`: no launcher, for the
  stand-in; `-UnknownBuild`). **After a build that FAILED nothing may be launched**: read the build's last line
  first (a game was once started on the old loader because the two commands were chained). **ONE GAME AT A TIME, and never start the Mac game while the Windows one runs**: they share a Steam account, and on
  2026-11-18 doing so got the Mac's Steam client logged off ("Logged In Elsewhere"); it did not log back on by
  itself, and the Mac game then finds no cloud saves.
- **`uv run tools/ck3.py <command>` is the one client.** `launch` (build, start unfocused and muted, wait until
  widgets exist, report the front app before and after), `status` (not running / starting / loading or stalled /
  running / CRASHED), `reload` (build, put the new core into the running game, print its status and what it said),
  `key NAME...` (press keys INSIDE the game one by one and print what the mod said after each: `up`, `enter`,
  `shift+tab`, `ctrl+down`, `a`), `type TEXT`, `nav [all]` (the screen as the mod has it: every stop with its size
  and the rows around focus; `all` for everything), `shot [NAME]` (a picture of what the game is drawing, see
  below), `core [CMD] [ARG]` (`status`, `dump`, `screens`, `loc KEY`, `fail [fault]`, `fail_screen KEY`,
  `nav contexts`),
  `spoken [SINCE]` (what the mod has said, by index), `voice on|off`, `say TEXT`, `play` (start the game for the
  user: in front, with sound, speaking), `tree [all|info] [--under NAME] [--brief]` (one widget's part of the tree;
  only the widgets with a name, a text or a tooltip), `tip`, `click TARGET [--full]`,
  `probe NAME [ARG] [--here]`, `build`, `log`, `front`, `quit` (the game's own Exit button; on Windows it also
  reports the exit code and what the event log says, and anything but "exit code 0" is a bug to look at), `kill`.
  `core click NAME` is the game's own click on the visible button of that .gui name (dev only; what the Windows
  quit presses). Run `status`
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
  OFF with one spoken line: no keys taken, no memory read. `tools/check.sh` clones the installed program file to
  `build/mac-builds/<steam build>/ck3` whenever that build has no copy (`gamepath.py keep`), so the patch after
  this one has something to be compared with. After a game patch: `sym.py dump`, `disasm_all.py`,
  `bindings.py`, `layout_check.py` (every offset of `src/mac/game_binding.cpp` against its function; it also says
  which of those functions changed shape since the build it last recorded and prints what changed in them: those
  want reading again, and when they have been, the older record in `build/layout/` is deleted), the
  regression walk, and only then add the new UUID. Steam patches the game the moment it stops running, on
  either machine, without a word: the first sign is this line. `CK3ACCESS_ANY_BUILD=1` in the game's environment runs the mod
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
  never from a static destructor. A fault or an exception in the core's tick: the loader calls its `ck3a_stop` at
  once (so its key filter does not outlive it), **loads it afresh a second later, and the new core says "ran into
  a problem and restarted"** and reads the screen again; the third failure inside two minutes is the last, with
  one spoken line ("has stopped ... restart the game"), until a `reload`. The game lives on throughout.
  A screen whose `build` throws only loses that screen for that render (the navigator logs it once).
- Underneath: `tools/mac/build.sh [probe ...]` builds into `~/Library/Application Support/CK3Access/dev` (the loader
  is skipped while the game runs), and `tools/mac/run.sh [game options]` starts the game directly with the loader
  injected, muted (FMOD's "no sound" output) and with the app's self-activation refused. On 2026-11-18 it reached
  the main menu in well under a minute.
- The server (loopback, port 8772) exists ONLY in a game started with `CK3ACCESS_DEV=1`, which `run.sh` sets, and
  answers only a request carrying the header `X-CK3Access: dev` (it can press keys in the game, and a web page can
  make a browser send a plain request to a loopback port). `ck3.py` sends it; by hand:
  `curl -H 'X-CK3Access: dev' 'http://127.0.0.1:8772/health'` (never touches the main thread),
  `/sym?name=<mangled>`, `/core?cmd=<command>[&arg=...]`, `/reload`, `/probe?name=<probe>[&arg=...][&thread=here]`.
  A player's game listens to nothing.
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
- `src/game/binding.h` with `src/mac/game_binding.cpp`: the game binding (see "Mac and Windows").
  `src/game/gui.h`: the game's widgets behind names, written against the binding. `src/game/scan.h`: surfaces
  and their rows, generically.
  `src/game/keys.h`: the SDL event filter, key ownership, keys handed back to the game, dev key pushes.
- `src/app/core.cpp`: the four entry points and the dev commands. `src/app/app.cpp`: the per-frame order (keys,
  surfaces, screens, input, type-ahead) and the default key bindings. `src/app/speech.h` with `src/mac/speech.cpp`.
- `src/app/item_nodes.h`: scan rows to graph nodes (click, tooltip on Space, names from tooltips).
  `src/app/surface_screen.h`: the fallback. `src/app/main_menu.cpp`: the first modelled screen, and the pattern
  for the next: find rows by the .gui names in their paths, never by position.
- **`src/app/modelled_screen.h`: the base class of every screen modelled on a surface.** It claims the surface,
  is active while it shows, is named by the window's `header_text`, sends Escape to the game, and calls the
  screen's `model(builder, surface)`. A model says when a part it cannot do without is missing (`need(under,
  name)`, `missing(what)`); a model that reports one, or builds nothing, for four seconds running GIVES THE
  SURFACE BACK TO THE FALLBACK until it closes, with a line in the log saying what was missing. So a game patch
  that renames a widget costs a screen its comfort, not its speech. Every `game::find` a model depends on should
  be a `need`. `core fail_screen KEY` makes a screen report a missing part, to watch it give up.
- **`captions` (`src/app/item_nodes.h`): the one rule for a text that names the control beside it** (the text
  before an unnamed field, dropdown or slider; the text after an unnamed check box; its closing colon dropped).
  `nodes_.label(items, i, frame)` gives a row's own text, else its caption, else its tooltip's first line, and
  `captions::is_caption(items, i)` says a text is not a row of its own. Use these, do not write the rule again.
- `src/app/settings.cpp`: the second modelled screen, and the pattern for a window whose rows the game lays out
  as separate widgets: walk the widgets by the .gui names, make each row with `game::describe` and
  `ItemNodes::node`, and pass what belongs to the row but lives elsewhere (the title's tooltip, the value text) as
  `RowExtras`. `src/app/dropdown_list.h`: the open, wait, list, pick sequence for a game dropdown.
- `src/app/join_game.cpp`: the pattern for a TABLE (rows with the same columns under headings): a `GraphSheet`,
  the row's button as the primary cell carrying the row's readout as extra parts, the other cells as texts, the
  headings from the game's own column buttons.
- `src/app/game_rules.cpp`: the third, and the pattern for a list the game does not build whole: rows made from
  the game's data (`src/game/rules.h`), identified by a key and no widget, with
  a `follow_...` function `app.cpp` calls to scroll the game's list. `src/app/dialogs.cpp`: one screen class for
  every small dialog. `src/app/text_entry.h`: typing into a game text field (the field gets the game's focus and
  the keys; the mod echoes what changed and keeps only Enter, Escape and Tab, which end it).
- What a node SAYS must be read from the game when it is said, not captured when the node is built: the navigator
  speaks a control's state from the render made BEFORE the key acted.
- Two kinds of pointer (`src/game/gui.cpp`). A widget reached THIS tick by walking down from the root is read
  directly (`binding::class_key`, `binding::live_string`: a guarded read is a system call, and one per widget
  was 9% of the main thread). A pointer kept from an earlier frame (inside a node's lambda) goes through
  `game::is_widget` first. **`is_widget` means "on screen now"**: not flagged destroyed, and hanging from the root
  with every ancestor listing the one below (the game takes a destroyed widget out of its parent first;
  `docs/game-facts.md`). Until 2026-11-18 it meant "has a vtable", which a destroyed widget still has. It costs
  a few system calls per ancestor: for the one widget about to be used, never inside a walk. Never use a kept pointer
  without it. What it cannot tell is a new widget built at a dead one's address under the same parent.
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
  its `entry:` line. Run it after adding a binding and after a game patch; it fails on a name the game lacks.
- `tools/layout_check.py [-v]`: every offset in `src/mac/game_binding.cpp` must appear in the code of the function
  its line names; numbers that are not offsets in code (flag bits, a vtable slot, enum values) are listed as NOT
  CHECKED. It records each function's shape per game build under `build/layout/` and reports the ones that
  changed since another build's record. Passing is necessary, not sufficient.
- `tools/walk.py [record | only NAME...]` and `tools/check.sh`: see "Build and test".
- `tools/dlc.py [off | mods ID... | on]`: every DLC off (the game's own `dlc_load.json`), for walking the game a
  player without DLC has; `mods` loads Steam Workshop mods as Paradox's launcher would (never one whose
  `supported_version` is older than the game: an outdated RICE crashed the game at load); `on` puts it back. **Before a release: `dlc.py off`, launch, walk, quit, `dlc.py on`.** What
  must hold: every screen is still read by its own model (content may go, a model may not fall back).
- `tools/win_rows.py [check | port NEW_EXE --exe OLD_EXE [--write]]`: the Windows rows against the Windows exe,
  and their carrying over to another build (see "Mac and Windows").
- In the VM (`vmps tools/win/<script>`): `copy_exe.ps1` (the installed exe and its build's identity, out to
  `build/windows-new/`); `ended.ps1` (holds the running game and says how it ended: exit code, crash reporter,
  event log; `ck3.py --win quit` uses it); `loads.ps1` (every library the game maps as it starts, in order, with
  paths: the tool for "why was the stand-in beside ck3.exe not picked up", on this machine or an x64 PC).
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

- **On Windows the same exit bug is a crash, and the same cure works through the GAME'S OWN `atexit`** (LIVE
  2026-11-19). With a tag tooltip made, Exit to Desktop ended in a heap-corruption crash (0xc0000374, no window,
  no crash reporter: only Windows' event log knows); with none, exit code 0. ck3.exe carries its own C library,
  so its exit list is not the loader's: the binding finds the game's `atexit` and the loader registers the
  zeroing there (`Services::zero_at_exit`'s third argument). **"The process is gone" is not "it exited
  cleanly"**: on Windows hold the process (`$p.Handle`) before it ends and read its exit code, and ask the
  Application event log; a first test that only watched the process list called this crash a clean exit.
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
- The walk and anything else that drives Settings: a slider at its maximum does not move right, so "right, then
  left" is not there-and-back (on 2026-11-18 that left Master volume at 90% until it was put back). Read the value
  first and step away from the end it is at.
- **A layout check that passes is not proof.** The live check at start (`game::root`: every child of the root names
  it as parent) passed on Windows with the WRONG root: the member before it is the default layer, whose children
  name it too. It now also requires the root to have no parent. When a check is cheap to satisfy, ask what else
  satisfies it.
- The first run after a game patch verifies the game's files for a minute at the main menu: Continue and Load
  say "No Save Game found" and the multiplayer buttons are disabled until it is done. The walk fails then; wait.
- Windows hands a CONSOLE program its starter's output pipe even when told to inherit nothing: a script that
  captures the launcher's output then waits for as long as the program it started lives. The self-test's
  stand-in is a windowed program for that reason (the game is one).
- `build/` is not all reproducible: the notes of how each Windows address was found, and the names file, are
  there and nowhere else. Never `rm -rf` a folder in it to make room for a new build's files; move it aside
  (on 2026-11-19 the notes were deleted that way and had to be taken back out of the session's transcripts).
- A user folder shared between two installs of the game shares `pdx_settings.txt`: the Mac writes renderer
  "Vulkan" and the Windows game then crashes at start in a VM with no Vulkan. Not the mod; `-dx11` overrides.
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
- A change is finished when `tools/check.sh` passes and, for anything touching the game, it was driven through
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
