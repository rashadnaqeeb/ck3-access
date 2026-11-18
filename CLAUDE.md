# CK3 Access — screen-reader accessibility mod for Crusader Kings III

A native mod loaded into the game process that reads the engine's own interface objects and speaks them. Developed on
the Mac, because the Mac build of the game carries the real name of every function; shipped for Windows as well,
because that is where the players are. Organised after Grimdark (`../gdaccess`); the closest sibling in mechanics is
Hades 2 Access (`../hades2`: native, Mac and Windows, loader plus reloadable core).

Dated history is in `docs/devlog.md`. **Append new dated notes there, not here**; add to this file only a durable
fact, rule or trap. Evidence for the game facts below is in `docs/re_mac_binary.md`.

## Game facts (Mac build, read statically 2026-11-18; nothing verified in a running game yet)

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
- Reaching things: `PdxTools::GetGuiContext()` returns the global GUI context (`GuiContextGUI*` is a
  `CPdxGuiContext*`); `CApplication::AccessInstance()` the application. Widgets: `AccessParent()`, virtual
  `GetText()` on text widgets, `GetTooltip()`, `GetWidgetInfo(CUTF8String&)` (the game's own text description of a
  widget), `CPdxGuiButtonBase::OnClick(SKeyModifiers const&)`. Context: `SendEvent`, `SetFocusWidget`,
  `AccessWidgetByWidgetId`, `AccessActiveTooltip`, tooltip added/removed callbacks, `AddEventFilter`. Console:
  `CConsole::RunCommandNow(CString const&)`.
- Input: SDL 2.26.5, statically linked (Windows uses SDL too). Path: `SDL_PollEvent` in
  `CSdlEvents::HandlePdxEventsNormal` -> `CGameInterfaceHandler::QueueInput` -> `CGameInterfaceHandler::HandleInput`
  -> `CPdxGuiContext::HandleInput`. `SDL_SetEventFilter`, `SDL_AddEventWatch` and `SDL_PushEvent` are present.
- Frame: `CApplication::Update(double)` (virtual, vtable offset 0x30) tail-calls `CApplication::UpdateOneFrame(bool)`;
  per-state "idlers" and their interface handlers hang off it. Rendering is Vulkan through MoltenVK.
- The game data binding functions .gui files call are named too (14,175 `DelegateFunction<...>` instantiations carry
  the real `&Class::Method`). 581 .gui files ship under `game/gui`, `jomini/gui`, `clausewitz/gui`.
- Signing: the game is ad-hoc, linker-signed, no hardened runtime, no entitlements, so `DYLD_INSERT_LIBRARIES` on
  the game binary should work. The launcher (`launcher/dowser`) IS hardened, so the variable must be set on the game
  itself, not the launcher. The launcher runs the game as `ck3 -gdpr-compliant`; `steam_appid.txt` is beside the
  binary. `game/_commandline_options.info` documents the options (`-debug_mode`, `-continuelastsave`,
  `-loadsave=`, `-skip_checksum`, `-disable_encyclopedia`, ...).
- User folder (saves, settings, logs, the game's mod list): `~/Documents/Paradox Interactive/Crusader Kings III`.
  It does not exist yet: the game has never been run on this Mac.
- Layout read so far, Mac arm64 1.21.0 only: `CString` / `CUTF8String` are libc++ `std::string` (24 bytes);
  `CPdxArray<T, int>` is a data pointer with the count 12 bytes in; `CPdxGuiWidget` flags +0xd0 (0x2 disabled, 0x8
  hidden), parent +0xe8, children +0xf0 with count +0xfc, name +0x1b0, tooltip object +0x1e8, type token +0x388;
  `CPdxGuiTextWidget` text +0x428. Each is listed with the function it was read from in `docs/re_mac_binary.md`.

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
- The Windows prototype of June 2026 (proxy `version.dll`, `Present` hook, RTTI resolver, text read live) is
  `src/win/proxy_prototype.cpp`; what it proved and its now-stale numbers are in `docs/re_windows_prototype.md`.
- Anything done on the Mac that Windows still needs goes in `docs/windows-todo.md` (create it with the first item).

## Where things stand (2026-11-18)

- Exists: the recon tools below, the fact sheets, the Windows prototype source. No mod code, no build system, no
  loader for the Mac.
- `docs/design-notes.md` holds the design ideas carried from the exploratory phase. They are ideas, not decisions;
  the old planning documents and roadmap were retired.
- Undecided, the user's call: the language (C++ recommended, Rust is what Hades 2 Access uses), a generic tree walk
  or window-by-window models, English only or localizable.

## What to find out first, in order (all need the game running)

1. Does an injected dylib load when the game binary is started directly with `DYLD_INSERT_LIBRARIES`, and does the
   game run normally without its launcher? What does Steam hand a launch-options wrapper as `%command%`?
2. How long does the game take to reach the main menu on this Mac, and with `-skip_checksum -disable_encyclopedia`?
3. Resolve names from the loaded image's symbol table (add the image slide) and call `PdxTools::GetGuiContext()`.
4. Which thread runs `CApplication::Update`, and does it keep running when the game is not the front window?
5. Walk the widget tree at the main menu and print class, name and text; compare with `GetWidgetInfo`.
6. Can `SDL_SetEventFilter` drop one key without disturbing the rest?
7. Activate one main-menu button through the engine (event or `OnClick`).
8. Speak one line through Prism.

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
- Windows side, from the exploratory phase, not rerun since: `tools/win_rtti_dump.py <ck3.exe>` (class names and
  vtables from RTTI, into `build/windows/`), `tools/win_disasm.py` (its hardcoded vtable RVAs are the June 2026
  build's), `tools/win/build-proxy.sh` and `deploy-proxy.sh` (Git Bash on Windows).
- All tool addresses are the file's preferred addresses (image base 0x100000000); at run time add the image slide.

## Traps and lessons

- Identical functions are folded into one address: a body that only returns carries 41,438 names. A name does not
  identify a folded address, a hook there hits every one of them, and callers listed for it are callers of all.
- Pointers stored in the file (vtables, the GOT) are chained-fixup encoded, not addresses. Use `vtable.py` or
  `macho.MachO.pointer`.
- Xcode's `llvm-objdump` on the universal binary takes minutes and ignored its address-range options. Use
  `tools/disasm.py`.
- Never name a tool after a standard-library module (`dis.py` shadows Python's `dis`).
- Nothing the game loads may live under `~/Documents`: macOS privacy protection made dyld abort Hades II's launch.
  This repo is under Documents, so a deploy step must copy to `~/Library/Application Support/`.
- A `NAME=value %command%` Steam launch option fails ("OS Error 260"); Hades 2 Access uses a small launcher app as
  the first word instead.
- From the sibling mods, to carry in from day one: never hold a game pointer or a graph node across frames (hold an
  identity and re-find it); never tear down from a library destructor; a crashed game can look alive (CK3 has its
  own crash reporter process, and the mod must not load into it); load and call Prism from one speech thread.
- The June 2026 Windows numbers (+0x390 text, +0x1B8 name, the vtable RVAs) are for an older build. Do not use them.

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

- Every player-facing KEY goes in README.md in the same change that adds or rebinds it.
- CHANGES.md is the player-facing changelog: each player-visible change gets a `- ` bullet under `# Unreleased` at
  the top, in plain player language, keys in backticks; a release renames the heading to `# <version> (<date>)`.
- Record every live experiment's result, pass or fail, in `docs/devlog.md` with its date.
- A fact goes in with the function or file it was read from and whether it was seen live; "read statically" and
  "verified in the running game" are different claims.
- Windows paths such as `C:\Users\rashadnaqeeb\Documents` in this repo are `~/Documents` on the Mac (a Windows 11
  VM shares the folder). Only the `parallels` skill may touch that VM, and only when the user has asked in the
  current conversation.
