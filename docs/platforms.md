# Two platforms: develop on the Mac, ship for Windows

The players are on Windows. The development machine is a Mac, on purpose: the Mac build of the game carries the name
of every function, class and global (docs/re_mac_binary.md), and the Windows build carries almost none. This file is
the plan for getting from one to the other, and for surviving game patches on both. Written 2026-11-18; the same day
the Windows 1.21.0 `ck3.exe` was copied to `build/windows/` (read-only, never run) and the first two methods below
were tried on it and worked ("Tried on 1.21.0", further down). Nothing was RUN on Windows when this was written; the
mod first ran in the Windows game that evening (devlog, "2026-11-18, evening: Windows").

## What the two builds share

- The source. Paradox ships `titus_rev.txt` and `clausewitz_rev.txt` with the game; when the Windows install shows
  the same two revisions as the Mac install, both were compiled from the same code. Then every class, every member,
  every function and every string literal exists in both, in the same relationships. Check this first, always.
- The engine design: the same widget classes, the same GUI context, the same input path. SDL is used on both (the
  June 2026 Windows RTTI map has `CSdlEvents`, `CPdxKeyboardSdl`, `CPdxMouseSdl`, `CPdxApplicationWindowSDL`).
- Class names. Windows keeps MSVC RTTI: every class with a virtual function has its mangled name and its vtable
  findable at run time (`tools/win_rtti_dump.py`; the June 2026 exe had 39,987 such classes). The Mac names the same
  classes.
- The game's data: .gui files, localization, script. Identical files.

## What differs

- Names. Mac: 2.49 million. Windows: class names only (RTTI) plus the strings in the code.
- The C++ library and ABI. Mac is clang with libc++ and the Itanium ABI; Windows is MSVC with its own library. So:
  - `std::string` (the engine's `CString` / `CUTF8String`) is 24 bytes on the Mac and 32 on Windows, with different
    small-string rules. Every member after a string sits at a different offset. Measured: the text of a text widget
    is at +0x428 on Mac 1.21.0 and was at +0x390 on the June 2026 Windows build; the widget name +0x1b0 against
    +0x1B8. (Different game versions too, so these two pairs are an illustration, not a conversion table.)
  - Vtables are laid out by different rules. Itanium: declaration order, two destructor slots. MSVC: one destructor
    slot, and overloads of the same name are grouped in reverse declaration order. `CPdxGuiWidget` has 72 slots on
    Mac 1.21.0; the June Windows build had 63.
  - Calling conventions (which register holds `this`, how a class is returned by value) differ, and so does the
    architecture: arm64 on this Mac, x64 on Windows.
- Getting in. Mac: `DYLD_INSERT_LIBRARIES` on the game binary. Windows: the loader beside `ck3.exe` as a stand-in
  `winmm.dll` (LIVE 2026-11-19; `src/win/proxy_exports.h`). NOT `version.dll`, the usual choice and what the June
  2026 prototype used: Windows' compatibility database now names `ck3.exe`, and the layer it applies loads the
  system's `version.dll` before the game's imports are resolved. A developer's run uses `ck3access_launch.exe`.
- Rendering. Mac: Vulkan through MoltenVK. Windows: Direct3D 11 (the prototype hooked `IDXGISwapChain::Present`).
  Irrelevant if the tick is an engine function rather than a graphics call.

## The rule this imposes on the code

Every fact about the game's insides is one of three kinds, and the code keeps them apart:

1. A name: "the function `CPdxGuiContext::SetFocusWidget`", "the global `(anonymous namespace)::GuiContext`", "the
   class `CPdxGuiTextbox`". The same on both platforms and across patches. The mod's logic is written against names.
2. A resolved location: the address of that function, the offset of that member, the index of that vtable slot. Per
   platform AND per game build. Lives in one table per platform (the "game binding"), never as a number in logic.
3. A layout convention: how a string or an array is stored. Per platform, constant across patches. Lives in one
   small header per platform.

On the Mac the binding table can fill itself at run time: the symbol table is part of the loaded image, so the mod
looks each name up when it starts (Hades 2 Access does this, `../hades2/native/macos/src/symbols.rs`). A game patch
that only moves code then costs nothing on the Mac. Member offsets are not in the symbol table on either platform;
they come from reading the code of a named function (below).

On Windows the binding table is data shipped with the mod, one row set per supported game build, and a version gate
refuses any build that is not in it (Grimdark's lesson: an unknown build means "the mod is off", spoken once, not a
crash).

## Getting a Windows table from the Mac's names

For each thing the mod uses, the Mac says what it is called and what it does; the job is to find the same thing in
`ck3.exe`. In rough order of how often each method applies:

- Virtual functions, through RTTI. Find the class's vtable on Windows by name, dump both tables, and walk them
  together. The slots are the same functions in a predictable different order (destructor slots, overload groups),
  and inherited slots keep their base-class position, so a handful of landmarks pins the rest. `GetText` on
  `CPdxGuiTextWidget` is found this way with no code reading.
- Functions that mention a string. A function that prints "Name: %s" (`CPdxGuiWidget::GetWidgetInfo`), logs an error
  text or looks up a named setting contains a reference to that literal on both platforms. Find the string in the
  exe, find the code that references it, and that is the function.
- Member offsets, from a matched function. Once a small function is matched (a getter, a setter, the debug-info
  printer), read the offset out of its Windows body the same way it was read out of its Mac body. `GetWidgetInfo`
  alone yields the name, type, size, scale and parent offsets, in the same order, on both.
- Constructors. A class's constructor writes its vtable pointer and initializes its members in declaration order on
  both platforms; with RTTI giving the vtable, the constructor is the function that stores it. Walking the two
  constructors side by side maps members that no small function touches.
- Call-graph neighbours. A function with no string and no vtable slot is called by, or calls, ones that are already
  matched; the Mac's `xref.py` says which, in which order.
- Globals. `PdxTools::GetGuiContext()` is three instructions on the Mac; on Windows the same three-instruction
  function exists, and its one data reference is the global.

Each matched item records HOW it was found (which string, which slot, which landmark), so that redoing it for the
next Windows build is a rerun, not a rediscovery. Grimdark's `tools/exe_reloc.py` does the build-to-build half of
this mechanically (matching functions by normalized body between two exes); the same approach applies between two
Windows builds of CK3 once there are two. Its Mac-to-Windows half is new work, and how much of it can be scripted
is unknown until tried.

Two cautions. The June 2026 Windows facts (vtable RVAs, +0x390) are from an older game version and are not
valid for 1.21.0; they stay in docs/re_windows_prototype.md as a record of method. And a Windows offset is never
inferred from a Mac offset by arithmetic: it is read from Windows code.

## Tried on 1.21.0 (2026-11-18, `tools/win_vtable.py`)

- Same source confirmed: the Windows and Mac installs have identical `titus_rev.txt`, `clausewitz_rev.txt` and
  `binaries/checksum.txt` (Steam build id 26622941 on both). The exe is not packed, still imports `VERSION.dll`
  (once the way in; see "What differs" for why it is `winmm.dll` now), is PE timestamp 0x6af5e8d0, and has RTTI for 49,714 classes. No PDB ships.
- Vtable walk: PASS. `CPdxGuiWidget` has 71 slots on Windows and 72 on the Mac; `CPdxGuiTextWidget` 79 and 80. Past
  the destructor, Windows slot i is Mac slot i + 1 for every slot, and every check agrees: slots that return a
  constant or do nothing are the same kind on both, the two pure-virtual slots land on the two pure-virtual slots,
  `AccessGfxType` loads +0xc8 on both, and function sizes rise and fall together. So on Windows 1.21.0: `GetText` is
  slot 74 (vtable offset 0x250), `GetWidgetInfo` 20, `Event` 13, `TooltipEvent` 48, `SetText` 71.
- Offsets from a matched function: PASS. Windows `GetText` is `lea rax, [rcx+0x450]`: the text is at +0x450 (Mac
  +0x428). Windows `CPdxGuiWidget::GetWidgetInfo` (RVA 0x4049660) holds the same strings in the same order as the
  Mac's ("Type: %s", "Name: %s", ..., "Enabled: %s") and reads the name from +0x1b8 (Mac +0x1b0), an MSVC string;
  the size floats are at +0x128 / +0x12c on both, since no string comes before them.
- Not tried that morning: non-virtual functions (`SetFocusWidget`, `EventHelper`, `OnClick`, the SDL functions),
  globals (`PdxTools::GetGuiContext`), constructors, a class with overloaded virtuals. The functions and the context
  global were found the same evening by strings and callers (devlog, "2026-11-18, evening: Windows") and are rows of
  `src/win/game_binding.cpp`.
- `tools/win_rtti_dump.py` counts at most 64 methods per vtable (an old cap); `win_vtable.py` gives the real count.

## Keeping Windows honest while developing on the Mac

- Platform code is only the loader (getting in, the binding table, the layout header, speech output, key names).
  Everything else compiles for both and is tested on the Mac.
- Anything done on the Mac that Windows still needs goes in a running list, `docs/windows-todo.md` (Hades 2 Access
  keeps one the same way).
- Windows questions get answered early, not at the end: the first Windows session came as soon as the Mac had a
  tick, a tree walk and one spoken line (2026-11-18, evening), and proved the binding-table idea.
- The Windows 11 VM on this Mac is available only when the user asks for it in that conversation (the `parallels`
  skill). The Windows exe can be read from the Mac without running it: `tools/win_rtti_dump.py <exe>` and
  `tools/win_disasm.py` work on a copy of `ck3.exe`.

## Game patches

- Mac, code moved only: nothing to do. Names resolve at start.
- Mac, a class gained or lost a member: the offsets read from code are stale. Each offset is recorded with the
  function it was read from, so the check is rerunning `tools/disasm.py` on those functions and comparing. This
  is a script since 2026-11-18: `tools/layout_check.py` checks every offset of `src/mac/game_binding.cpp` against its
  function and reports the functions whose shape changed since the last recorded build.
- Mac, a function was renamed, removed or its signature changed: the start-up lookup fails for that name. A failed
  lookup turns off the feature that needs it, says so in the log and on the dev server, and never guesses.
- Windows, any patch: the exe is relinked and every address moves. The build is unknown to the version gate, so the
  mod stays off until the rows are carried over. DONE FOR REAL on 2026-11-19 (Steam build 26622941 to 26757580,
  a hotfix): `tools/win_rows.py port NEW_EXE --exe OLD_EXE --write` found all 25 functions the rows call, the 4
  globals and the vtable by itself (a function is matched by its own bytes with every address in them left out;
  a global is read from the same instruction of a function that refers to it), rewrote the source, and the
  regression walk in the game then matched the readings recorded on the old build. What it cannot do is a
  function whose code changed: that one is found again by hand, with the Mac as the guide, as the first time.
- Both: **keep the previous build's program file**, or there is nothing to compare the new one with. Steam
  replaces it the moment the game stops; on 2026-11-19 the Mac's old binary was gone before anyone looked, and
  eight functions that "changed shape" could only be read afresh, not compared. Windows exes are kept as
  `build/windows-<steam build>/` and the Mac binary as `build/mac-builds/<steam build>/ck3` (a clone, `cp -c`:
  it costs no disk until Steam replaces the original). `tools/layout_check.py` also keeps each function's
  instructions per build since that day, and prints what changed.
- Never speak data read through a location that failed its check. A wrong offset reads garbage and says it
  confidently, which is the worst failure for a blind player.
