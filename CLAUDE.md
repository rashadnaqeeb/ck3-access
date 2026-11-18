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
  `docs/re_mac_binary.md`; the probes keep them in `spikes/mac/probes/game.h`.
- Widget text is the game's formatted source, not plain text (LIVE): byte 0x15 opens a tag that runs to a space
  (`high`, `bold`, `V;`, `E;`, `TOOLTIP:GAME_CONCEPT,culture`) and 0x15 followed by `!` closes it; byte 0x16 opens an
  icon name closed by `!`. The mod needs a cleaner, and the `TOOLTIP:` tags mark the words that have their own tooltip.
- Tooltips without a mouse (LIVE): build a `CPdxGuiTooltipEvent` and pass it to
  `CPdxGuiContext::EventHelper(widget, widget, &event)`; the widget fills a `CPdxGuiTooltip` whose first pointer leads
  to the text (strings at +0x10, +0x28, +0x40) and whose +0x18 is a custom tooltip widget when there is one. This
  named every unlabeled icon button on the main menu. Layout and method: `spikes/mac/probes/tip.cpp`.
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

- Exists and tested (104 unit tests, no game needed): the build, and the engine-free core in `src/core/` (below).
- Exists, proven live once, but still a spike: the research loader and probes for the Mac (`spikes/mac/`, "The dev
  loop" below): injection, name lookup, a tick on the game's thread, a fault guard, the tree walk, tooltips,
  activation, key filtering and key delivery, speech through the user's reader.
- Not started: any mod code that touches the game. Next, in order: the loader and reloadable core proper (the
  spike's loader is the sketch), with the binding table, speech and SDL key ownership; then the main menu as the
  first `Screen`, and the honest fallback screen for windows nobody has modelled.
- Open research: rich (widget) tooltips, nested and locked tooltips; the engine's own controller navigation;
  everything past the main menu; on Windows, non-virtual functions and globals, and running anything at all.
- `src/core/game_text.h` (the markup cleaner) was written from the format as recorded, not from a wide sample of
  real strings: check it against live text first.
- No translation has been heard by anyone. No licence file for the project itself yet (the user's call).
- The user's Paradox account is logged in (the first-run prompt was answered Yes on 2026-11-18, at their word).
- `docs/design-notes.md` holds the remaining design ideas; the old planning documents and roadmap were retired.

## Build and test

- `cmake -S . -B build/mac -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo` once, then
  `cmake --build build/mac --target check` builds the core and runs its tests (a few seconds). C++20, clang.
  Nothing else is built by CMake yet; the spike has its own `spikes/mac/build.sh`.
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

## The dev loop (the research spike, `spikes/mac/`)

- **`uv run tools/ck3.py <command>` is the one client**: `launch` (build, start unfocused and muted, wait until
  widgets exist, report the front app before and after), `status` (not running / starting / loading or stalled /
  running / CRASHED), `tree [all|info]`, `tip`, `click TARGET [--full]`, `probe NAME [ARG] [--here]`, `say TEXT`,
  `log`, `front`, `quit` (the game's own Exit button), `kill`. Run `status` after any call that times out, before
  relaunching anything.
- Underneath: `spikes/mac/build.sh [probe ...]` builds the loader and the probes into
  `~/Library/Application Support/CK3Access/dev` (the loader is skipped while the game runs), and
  `spikes/mac/run.sh [game options]` starts the game directly with the loader injected, muted (FMOD's "no sound"
  output) and with the app's self-activation refused. On 2026-11-18 it reached the main menu in well under a minute.
- `curl 'http://127.0.0.1:8772/health'`, `/sym?name=<mangled>`, `/probe?name=<probe>[&arg=...][&thread=here]`. A probe
  is one .cpp exporting `probe_run` (`spikes/mac/probe.h`); it runs once on the game's main thread under a fault guard
  (a bad pointer comes back as "PROBE FAULTED", the game lives) and its text output is the response. Probes so far:
  `hello`, `tree` (`arg=all`, `arg=info`), `text`, `tip`, `sdl` (`arg=esc` pushes Escape), `speak`, `click`
  (`arg=name`, `name@ancestor`, `text=Label`, prefix `full:` for press and release events).
- `sample ck3 2 -file out.txt` gives every thread's stack with real function names.
- Logs: the loader's `loader.log` and the game's output `game.out` in the install folder; the game's own under the
  user folder's `logs/`.

## Tools (Python: `uv run tools/<script>.py`; the root `pyproject.toml` declares capstone, numpy, pefile)

- `tools/gamepath.py`: finds the install through Steam's library files (`CK3ACCESS_GAME_DIR` overrides); prints the
  build's identity.
- `tools/sym.py dump`: writes the symbol table as text to `build/symbols/` (about 8 seconds, 670 MB; **rerun after
  every game patch**, the other tools warn when the binary is newer than the dump). `sym.py find REGEX [-t tT] [-c]`
  searches demangled names; `sym.py class NAME` lists a class's vtable and member functions; `sym.py src REGEX` lists
  functions by source file or library. The `.tsv` files are plain text: Grep works on them directly.
- `tools/disasm.py NAME|0xADDR [count]`: disassembles one function by name, with calls, branches, string literals
  and data references annotated. The name must match one function; parameters disambiguate overloads.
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
- Activate things through the game's own handlers, so their sounds and checks run. **No synthesized input to the
  real desktop and no focus stealing: the user is blind and their screen reader lives there.**
- Never speak data read through a location that failed its check. An unknown game build means the mod is off, with
  one spoken line saying so.
- Hook as lightly as possible: call or read, then replace a pointer the engine calls through, then patch code only
  as a last resort.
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
