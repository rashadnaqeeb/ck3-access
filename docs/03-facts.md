# Facts, progress, and open probes

Resume here. What is proven in the live game, the concrete numbers to build on, the
toolchain, and what is unresolved. Game version: current CK3 as of 2026-07-05; the game
has not patched since these facts were derived (2026-06), so all RVAs and offsets below
are valid until the next patch (then see 07-patches.md).

## Proven in the live game

- Foothold. Proxy version.dll loads in ck3.exe; export forwarding does not break startup.
- Render-thread hook. IDXGISwapChain::Present (vtable index 8) hooked via a
  throwaway-device vtable read; fires every frame on the render thread; game renders
  normally.
- RTTI anchor. CInterfaceApplication, CPdxGuiTree, CPdxGuiTextbox, etc. resolved by
  mangled name to their vtables at runtime; the live CInterfaceApplication instance found
  by scanning for its vtable pointer. Runtime vtable VAs match the static RVAs exactly, so
  static and dynamic agree (the "why we trust offline offsets" argument in 07-patches.md).
- Text read (the make-or-break). The on-screen text class is CPdxGuiTextbox (render twin
  CPdxGuiGfxTypeTextbox). Display text is a plain MSVC std::string member, readable
  directly - NOT a formatter-deferred value (at least for static text). Real strings read
  live: "Finalizing Load", "Initializing Game...", and named widget/text pairs like
  piety_value = "247".

## Numbers

Vtable RVAs (add the live module base; ASLR moves it, so always resolve by name at
runtime - these are for static work and cross-checking):

- CPdxGuiWidget         vtable RVA 0x4504EA0  (63 vmethods)  base widget
- CPdxGuiTextWidget     vtable RVA 0x450E7C0  (64)           : CPdxGuiWidget
- CPdxGuiTextbox        vtable RVA 0x451BC90  (64)           : CPdxGuiTextWidget
- CPdxGuiContainer      vtable RVA 0x45177A0  (64)           : CPdxGuiWidget
- CPdxGuiTree           vtable RVA 0x4515BA8  (63)           : CPdxGuiWidget
- CPdxGuiGfxTypeTextbox vtable RVA 0x451EFE8  (10)           : CPdxGuiGfxTypeTextWidget
- CInterfaceApplication vtable RVA 0x4093158  (27)           : CGameApplication :
  CJominiApplication : CApplication : CPdxRunner

Every visible widget derives from CPdxGuiWidget (via CPdxGuiEventFilter), so the base
layout (parent, children, name, visibility, screen rect) is what a generic tree walk reads.

Member offsets (runtime-observed; lock statically via the constructor when generating
offsets.h):

- CPdxGuiTextbox / CPdxGuiTextWidget:
  - +0x1B8  std::string  widget name / id (e.g. "piety_value", "header_text")
  - +0x390  std::string  display text (the on-screen string); static disassembly touches
    a member cluster at 0x378..0x3F8, consistent.

MSVC std::string layout (x64, 32 bytes): bytes 0-15 union(char buf[16] | char* ptr);
byte 16 size_t size; byte 24 size_t capacity. capacity == 15 means small-string, data
inline; capacity > 15 means data via the pointer at offset 0.

Build / inject facts:

- ck3.exe imports version.dll, winmm.dll, dxgi.dll, d3d11.dll (verified with pefile).
- No anti-cheat (single-player, Steam).
- Toolchain: clang-cl (LLVM) builds the x64 DLLs; full MSVC 14.51 also present; Windows
  SDK 10.0.26100. Build flags and the Git-Bash path-conversion gotcha live in
  scripts/build-proxy.sh.
- Probe log: %USERPROFILE%\Documents\Paradox Interactive\Crusader Kings III\logs\
  ckaccess_probe.log (the user logs dir is always writable; the game binaries dir is
  under Program Files, so deploy may need elevation).
- Deploy: copy real System32 version.dll into the game binaries dir as version_orig.dll,
  put our version.dll beside it; revert by deleting both (scripts/deploy-proxy.sh).

## Static reverse-engineering toolchain (no Ghidra, all text)

- tools/rtti_dump.py (pefile): walks MSVC RTTI to emit every class, vtable RVA(s), bases,
  and virtual method RVAs. Writes docs/rtti-map.txt.
- tools/disasm.py (capstone): dump <rva> disassembles one function; members <rva> lists
  the this-relative offsets a function touches (how +0x390 / +0x1B8 were cross-checked).

These two scripts plus the live RTTI resolver are the whole static workflow. With the dev
server up, discovery happens live via probes first and gets locked statically after
(02-dev-loop.md); the static pass remains authoritative for offsets.h and the patch
runbook.

## Code state

src/proxy/version_proxy.cpp is the single-DLL prototype: forwarders, DllMain, Present
hook, RTTI resolver (resolve_vtable / classify_vtable), guarded readers (readable_run,
read_msvc_string), and a Ctrl+Alt+S heap-census scan. The resolver and readers migrate
into core; the census scan is scaffolding that becomes the first probes. The core/logic
split and the server (02-dev-loop.md) are not built yet.

Known fix to make during the core migration: resolve_vtable takes the first Complete
Object Locator matching the type descriptor, but multiple-inheritance classes have one COL
per subobject; require the COL offset field (COL+4) == 0 to pin the primary vtable,
otherwise instance scans (first qword == vtable) can silently miss.

## Open probes, in order

1. Keyboard interception. Can a low-level keyboard hook (WH_KEYBOARD_LL) capture AND
   suppress our navigation keys against CK3, or does CK3 read raw input, in which case we
   must hook the engine's own input read? Top risk, unresolved. The prior OCR mod's
   AutoHotkey only touched keys CK3 ignores, so it is no evidence either way.
2. Background presenting. Does CK3 keep calling Present when unfocused/minimized? The dev
   loop drives an unfocused game; if presentation stops, the pump stalls (02-dev-loop.md).
   Check the game's own pause-on-focus-loss settings first.
3. CPdxGuiWidget base layout: parent pointer, children container (type + offset), name
   offset (confirm +0x1B8 on the base, not just textboxes), visibility flag, screen rect
   (candidates near +0x110/+0x114/+0x128). The rect unblocks clicking (05-input.md); the
   children container unblocks the tree walk. First live-probe target.
4. Dynamic data-bound text. Static text reads cleanly; confirm a live gold value or
   character name reads as a clean std::string in a fully in-game scan.
5. Focused-widget pointer. Does the engine expose a readable focus pointer? Likely minor:
   CK3's keyboard nav is weak, we mostly drive our own cursor.
6. Version canary. On load, record the game build and validate each anchor; on failure
   log loudly and refuse to speak suspect data (07-patches.md). Build into core /status.

## Research leads and external resources

- dump_data_types console command writes CK3's full GUI data-function library to
  Documents/Paradox Interactive/Crusader Kings III/logs/data_types: the offline map of
  everything readable or publishable as text.
- FearLess Cheat Engine maintains per-patch CK3 memory tables (root character, gold,
  piety, prestige, dread; gold is fixed-point, value times 2^15). A core-stat shortcut
  and a second externally-maintained offset source.
- CK3's map ships as extractable data files (province definitions, adjacencies): the
  route to the map adjacency graph for the map epic (09-agami-notes.md).
