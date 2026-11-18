# The Windows prototype (2026-06, exploratory)

What the first phase proved in a live Windows game, with its numbers. The game has been patched since, so every
number here is STALE for 1.21.0 and is kept as a record of method and of what is known to work on Windows. The code
is `src/win/proxy_prototype.cpp` (a single-DLL prototype; built with `tools/win/build-proxy.sh`, installed with
`tools/win/deploy-proxy.sh`, neither rerun since the 2026-11-18 restructure). The full RTTI map of that build is at
`build/windows-2026-06/rtti-map.txt` on the development Mac only (generated from the game's exe, never committed).

## Proven in the live game (Windows, 2026-06)

- Foothold. `ck3.exe` imports `version.dll`, `winmm.dll`, `dxgi.dll`, `d3d11.dll`. A proxy `version.dll` beside the
  exe loads in-process; forwarding the 17 real exports to a shipped `version_orig.dll` (a copy of System32's) does not
  break startup. No anti-cheat (single-player, Steam). Revert by deleting both files. The binaries folder is under
  Program Files, so deploying may need elevation.
- A per-frame hook on the render thread. `IDXGISwapChain::Present` (vtable index 8), found by reading the vtable of a
  throwaway device; fires every frame; the game renders normally.
- RTTI anchoring. `CInterfaceApplication`, `CPdxGuiTree`, `CPdxGuiTextbox` and others resolved by mangled name
  (`.?AVCPdxGuiTextbox@@`) to their vtables at run time; the live `CInterfaceApplication` found by scanning for its
  vtable pointer. Run-time vtable addresses matched the static RVAs exactly (resolved 0x7FF6A9063158 with module base
  0x7FF6A4FD0000 is RVA 0x4093158), so offsets derived offline are valid live and the reverse.
- Reading text, the make-or-break. The on-screen text class is `CPdxGuiTextbox` (drawn by `CPdxGuiGfxTypeTextbox`).
  Its display text is a plain `std::string` member, readable directly. Real strings read live: "Finalizing Load",
  "Initializing Game...", and name and text pairs such as `piety_value` = "247".

## Numbers of that build (stale)

- The exe had about 65,810 RTTI type descriptors with names; 39,987 classes with vtables.
- Vtable RVAs and virtual-method counts: `CPdxGuiWidget` 0x4504EA0 (63), `CPdxGuiTextWidget` 0x450E7C0 (64),
  `CPdxGuiTextbox` 0x451BC90 (64), `CPdxGuiContainer` 0x45177A0 (64), `CPdxGuiTree` 0x4515BA8 (63),
  `CPdxGuiGfxTypeTextbox` 0x451EFE8 (10), `CInterfaceApplication` 0x4093158 (27). `CInterfaceApplication` derives
  from `CGameApplication`, `CJominiApplication`, `CApplication`, `CPdxRunner`. Every visible widget derives from
  `CPdxGuiWidget` through `CPdxGuiEventFilter`.
- Members of `CPdxGuiTextbox` / `CPdxGuiTextWidget`, observed live and cross-checked by disassembly: +0x1B8 the
  widget name, +0x390 the display text (the code touches a member cluster at 0x378 to 0x3F8).
- MSVC `std::string` (x64, 32 bytes): bytes 0 to 15 are the inline buffer or a pointer; size at 16; capacity at 24.
  Capacity 15 means the text is inline, more means it is behind the pointer. This layout does not change with game
  patches.

## Toolchain used

- clang-cl (LLVM) for the x64 DLL; MSVC 14.51 and Windows SDK 10.0.26100 present. From Git Bash, pass compiler flags
  with a dash, since slash flags get rewritten into paths.
- `tools/win_rtti_dump.py` (pefile): every class, its vtable RVAs, bases and virtual method RVAs.
- `tools/win_disasm.py` (capstone): `dump <rva>` disassembles one function; `members <rva>` lists the this-relative
  offsets a function touches; `getters` lists trivial member getters per class.
- Probe log: `%USERPROFILE%\Documents\Paradox Interactive\Crusader Kings III\logs\ckaccess_probe.log` (the user logs
  folder is always writable).

## Known defects in the prototype

- `resolve_vtable` takes the first Complete Object Locator matching the type descriptor, but a class with several
  bases has one per subobject. Require the locator's offset field (at +4) to be 0 to pin the primary vtable;
  otherwise an instance scan (first 8 bytes equal the vtable) can silently miss.
- Keys are polled with `GetAsyncKeyState` in the Present hook (Ctrl+Alt+S starts a heap census scan). Good enough for
  dev triggers; it cannot suppress a key.

## Questions it left open on Windows

1. Can keys be captured AND suppressed? An OS-level keyboard hook against a game that may read raw input was the top
   risk. The SDL event filter (docs/design-notes.md) is the new first answer, since the Windows build uses SDL as well.
2. Does the game keep presenting when unfocused or minimized?
3. The `CPdxGuiWidget` base layout on Windows: parent, children, name on the base, visibility, rectangle.
4. Dynamic data-bound text: static text read cleanly; a live gold value or character name was not yet confirmed.
5. A readable focused-widget pointer.
6. A version canary: record the game build, validate each anchor on load, refuse to speak suspect data.

How these get answered now: the Mac build answers "what is it and how does it work" by name, and
docs/platforms.md describes carrying each answer to Windows.
