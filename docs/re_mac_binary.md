# The Mac build, read statically (2026-11-18)

Everything here was read from the files on disk with `tools/` and the system's `otool`, `codesign` and `nm`, before
the game had ever run on this Mac. The first live session followed the same day and confirmed the injection, the
main-thread frame, the GUI context, every `CPdxGuiWidget` and `CPdxGuiTextWidget` offset below and the SDL filter;
its results are in docs/devlog.md and docs/game-facts.md, and a "live: unverified" below that they cover is now verified.
Still unverified live: the `CPdxGuiContext` focus pointer at +0xe0, anything past the main menu, the x86_64 slice. The short version lives in docs/game-facts.md; this
file is the evidence and the way to reproduce it.

## Identity of the build

- Crusader Kings III 1.21.0 "Florin", Steam app 1158310, Steam build id 26622941, installed 2026-11-17.
- Paradox ships the source revisions beside the binaries: `titus_rev.txt` a6e41a03e89247a71403a70c9e28c80bdbdc9212
  (branch `release/1.21.0`, "titus" is CK3's code name) and `clausewitz_rev.txt`
  a6347a08962b9a080c618ca079e067787dd4b6c8 (branch `titus/release/1.21.0`). `binaries/checksum.txt` is
  17ef4c7a39318dd1813da6516c468d18. `uv run tools/gamepath.py` prints all of it.
- The executable is `binaries/ck3.app/Contents/MacOS/ck3`: one universal Mach-O, 904,247,648 bytes, SHA-256
  68035a1c51e7d0277823b774b7ea2aae453b435b489dd11744189baba6d6bf81. Two slices: x86_64 (473,614,368 bytes, UUID
  E4889567-A8AB-302E-B15C-FC90F0C0F6BE) and arm64 (430,618,976 bytes, UUID AAE77BB2-99BF-3496-B8B9-F3FE260CC8C0).
  Built for macOS 13.4 or later with the 15.4 SDK. This Mac is arm64 (macOS 27.2.1), so the arm64 slice is what runs
  and what every tool reads by default.
- The Mach-O UUID of the slice is the right thing for a version gate to compare: it changes with every relink.

## The binary is not stripped

- The arm64 symbol table has 5,633,327 entries: 2,488,000 named symbols with an address, 3,144,025 debug-map entries
  and 1,302 imports. The x86_64 slice has 5,855,009 entries.
- Of the named symbols, 919,525 are code (829,732 local, 89,793 exported), and there are 51,518 vtables and 299,589
  typeinfo names. Local functions keep their names too: `CPdxGuiTextWidget::GetText() const` is a local symbol.
- Names are full Itanium-mangled C++: class, method, every parameter type, const-ness. Demangled examples:
  `CPdxGuiContext::SetFocusWidget(CPdxGuiWidget*, PdxGui::EFocusPolicy, PdxGui::EFocusReason)`,
  `CPdxGuiButtonBase::OnClick(SKeyModifiers const&)`, `CConsole::RunCommandNow(CString const&)`.
- Globals are named: `(anonymous namespace)::pApplicationInstance`, `(anonymous namespace)::GuiContext`,
  `CUTF8String::NullString`.
- The debug map (the "stabs" entries a linker leaves so a debugger can find the object files) is intact: 2,541 object
  files, each with its source directory, source file name and the list of its functions with their sizes. 598,627
  functions have an exact size and a source file this way. The object files themselves are on Paradox's build machine
  (`/Users/pdxadmin/builds/builds/shared/gsg/ck3/titus/...`), so there is no DWARF: names and sizes, but no struct
  layouts, no local variables, no line numbers. Member offsets still come from reading code.
- What has NO symbol: anything the compiler inlined (most one-line getters: there is no `CPdxGuiWidget::GetName` or
  `IsVisible`), and identical bodies are folded into one address (see Traps).

## Where the code came from

The debug map names the static libraries. The ones that matter, with their object-file counts:

- `source/logic/libgame_logic.a` 257, `libgame_database_types.a` 159, `libgame_logic_utilities.a` 85,
  `libgame_script.a` 84, `libgame_managers.a` 71, `libgame_effects.a` 67, `libgame_triggers.a` 64, `libgame_ai.a` 57,
  `libgame_commands.a` 39, `libgame_character.a` 32: the game's rules and data.
- `source/interface/libgame_interface_ui.a` 215 and `libgame_interface.a` 184: CK3's own windows and HUD (the C++
  side of each .gui window: `CCharacterWindow`, `COutliner`, `CFaithWindow`, ...).
- `clausewitz/pdx_gui/libpdx_gui.a` 151: the widget toolkit (`CPdxGuiWidget` and everything derived from it,
  `CPdxGuiContext`, tooltips, layouts, the data binding glue).
- `clausewitz/pdx_core` 129, `pdx_gfx2` 85, `clausewitzlib` 42, `pdx_graphics` 30, `pdx_input` 19, `pdx_audio2` 10,
  `pdx_settings` 9: the engine.
- `jomini/modules/*`: the shared grand-strategy layer (`script_system` 52, `province_map_interface` 52, `core` 49,
  `portraits` 28, `audio` 27, `core_interface` 21, `session` 14, `multiplayer`, `coat_of_arms`, `frontend_gui`,
  `tutorial_gui`, ...). Paradox's in-house tools are linked in too (`map_editor` 97, `tools_core` 57, `pdx_guieditor`
  14, `pdx_nodeeditor` 22).
- `uv run tools/sym.py src REGEX` lists the functions of any source file or library, for example
  `sym.py src 'pdx_gui_context\.cpp'`.
- Statically linked third parties, visible by their symbols: SDL 2.26.5 (`SDL_GetVersion` writes 2, 26, 5), FreeType,
  the Vulkan Memory Allocator, PLCrashReporter.
- Dynamic libraries, from `ck3.app/Contents/Frameworks` through `@rpath` (`@executable_path/../Frameworks/`):
  `nakama-sdk`, `libfmod`, `libfmodstudio`, `libdxcompiler.3.7`, `libsteam_api`, `libBink2Mac`, `libPDXSDK`. Also there
  but not link-time dependencies (loaded at run time): `libvulkan`, `libMoltenVK`, `Noesis`, `libpops_api`. The C++
  runtime is the system's libc++.

## Signing and injection (static evidence; live: unverified)

- `codesign -dvvv` on the game: `Signature=adhoc`, `flags=0x20002(adhoc,linker-signed)`, no team identifier, no
  entitlements, no sealed resources. That is the signature the linker adds by itself: the hardened runtime is NOT
  enabled and there is no library validation. There is no `__RESTRICT` segment either.
- So, by the rules, `DYLD_INSERT_LIBRARIES` is honored when the game binary is started with that variable set, and an
  unsigned or ad-hoc signed dylib may be loaded into it. Hades 2 Access (`../hades2`) injects the same way.
- The launcher is different: `launcher/dowser` is signed by Paradox Interactive AB (team QCZVRHRS7Y) WITH the hardened
  runtime (`flags=0x10000(runtime)`). A hardened process ignores `DYLD_*` variables and dyld removes them from its
  environment, so a variable set on the launcher is not expected to reach the game it starts. Plan on starting the
  game binary directly, as Hades 2 Access does: Steam launch options `<wrapper app> %command%`, the wrapper adds the
  dylib to `DYLD_INSERT_LIBRARIES` and execs the game (`../hades2/scripts/macos/Hades2Access.app`; a bare
  `NAME=value %command%` fails in Steam with "OS Error 260").
- The injected dylib and everything it loads must live outside `~/Documents`: dyld aborted Hades II's launch with
  "file system sandbox blocked open()" while the dylib was under Documents (macOS privacy protection). This repo is
  under Documents, so a deploy step copies to `~/Library/Application Support/`.
- The launcher starts the game as `../binaries/ck3.app/Contents/MacOS/ck3 -gdpr-compliant`
  (`launcher/launcher-settings.json`; the debug-mode alternative adds `-debug_mode`). `steam_appid.txt` (1158310) sits
  beside the binary, which is what lets a Steam game start outside Steam's Play button while Steam is running.
- Modifying code pages of an ad-hoc signed, non-hardened process is allowed on Apple Silicon macOS in principle
  (that is how Frida and Dobby work), but it is the last resort here: docs/design-notes.md, Pieces.
- Open, to settle live: that the injected dylib really loads; whether the game complains when not started by the
  launcher (mods and DLC are chosen in the launcher and written to `dlc_load.json` in the user folder); what Steam's
  "launch options" wrapper form (`/path/to/wrapper %command%`) receives as `%command%` for this game.

## Window, input and frame

- SDL 2.26.5 is statically linked with its Cocoa backend (`-[SDLApplication sendEvent:]`, `SDLWindow`, `SDLView`).
  Its whole public API is in the symbol table, including `SDL_AddEventWatch`, `SDL_SetEventFilter`, `SDL_PushEvent`,
  `SDL_PeepEvents`, `SDL_GetKeyboardState`, `SDL_WarpMouseInWindow`. The Windows build uses SDL too: the June 2026
  Windows RTTI map has `CSdlEvents`, `CPdxKeyboardSdl`, `CPdxMouseSdl`, `CPdxApplicationWindowSDL`.
- The input path, read from the call sites (`tools/xref.py`): `SDL_PollEvent` is called from
  `CSdlEvents::HandlePdxEventsNormal(CPdxEventHandler*, CMouse*, CKeyBoard*, CController*, CInputModeHandler*)` (and
  from `CSdlEvents::PollEventsButIgnore()`). Events become `CInputEvent`s (built from `CKeyEvent`, `CMouseEvent`,
  `CTextInputEvent`, `CGamepadEvent`), are queued with `CGameInterfaceHandler::QueueInput(CInputEvent const&)` (the
  frontend, in-game and join-server idlers each forward to it), and are consumed by
  `CGameInterfaceHandler::HandleInput()`, which calls `PdxGuiHandleInput(GuiContextGUI*, CPdxArray<CInputEvent, int>&)`,
  a direct jump into `CPdxGuiContext::HandleInput(...)`. Inside, `HandleKeyEvent`, `HandleMouseEvent`,
  `HandleTextInputEvent` and the action-mapping variants do the routing.
- So there are three named places to watch, add or drop input without touching the OS: SDL's own event filter and
  watch, the game's input queue, and the GUI context's single input entry.
- The frame: `CApplication::Update(double)` is virtual (slot offset 0x30 in the vtables of `CApplication`,
  `CJominiApplication`, `CGameApplication`, `CInterfaceApplication`) and tail-calls
  `CApplication::UpdateOneFrame(bool)`. Per-state work hangs off "idlers" (`CJominiIdler::UpdateOneFrame()`, the
  frontend, in-game and load-screen idlers) and their interface handlers (`CFrontEndInterfaceHandler::Update()`,
  `CIngameInterfaceHandler::Update()`, `CProgressbarInterfaceHandler::Update()`, all calling
  `CGameInterfaceHandler::Update()`). The load screen pumps the GUI's input itself
  (`CJominiLoadScreenGraphics::RenderLoadScreen`).
- Rendering is Vulkan through MoltenVK (the Vulkan Memory Allocator and `SDL_Vulkan_*` are in the binary; `libvulkan`
  and `libMoltenVK` are in Frameworks with an ICD file under `Resources/vulkan/icd.d`). There is no Direct3D
  `Present` to hook on the Mac, and no need for one: the tick can be a named engine function.
- Live: unverified which thread runs the frame and the GUI (expected: the main thread, as SDL's Cocoa backend needs),
  and whether the game keeps updating while it is not the front window.

## The GUI toolkit, by name

- 130 `CPdxGui*` classes have vtables. Widgets: `CPdxGuiWidget` (the base), `CPdxGuiContainer`, `CPdxGuiWindow`,
  `CPdxGuiTextWidget`, `CPdxGuiTextbox`, `CPdxGuiEditbox`, `CPdxGuiButtonBase`, `CPdxGuiPushButton`,
  `CPdxGuiCheckButton`, `CPdxGuiButtonGroup`, `CPdxGuiDropdown`, `CPdxGuiIcon`, `CPdxGuiProgressBar`,
  `CPdxGuiScrollArea`, `CPdxGuiScrollBar`, `CPdxGuiTabBar`, `CPdxGuiTabWidget`, `CPdxGuiStackedWidget`,
  `CPdxGuiTree`, the layouts (`CPdxGuiHBoxLayout`, `CPdxGuiVBoxLayout`, `CPdxGuiFlowContainer`, `CPdxGuiGridBox`,
  `CPdxGuiFixedGridBox`, `CPdxGuiDynamicGridBox`, `CPdxGuiOverlappingItemBox`), charts, `CPdxGuiContextMenu`,
  `CPdxGuiTooltipText`. Each drawable has a `CPdxGuiGfxType*` twin. Events are classes too (`CPdxGuiMouseEvent`,
  `CPdxGuiKeyEvent`, `CPdxGuiFocusEvent`, `CPdxGuiTooltipEvent`, ...).
- Reaching the GUI: `PdxTools::GetGuiContext()` returns the global `(anonymous namespace)::GuiContext` (three
  instructions: load the global, return). `GuiContextGUI*` and `CPdxGuiContext*` are the same pointer (the
  `PdxGuiHandleInput` wrapper jumps straight through). `CApplication::AccessInstance()` returns
  `(anonymous namespace)::pApplicationInstance` the same way.
- `CPdxGuiWidget` has 267 member functions with their own symbol. The ones a screen reader wants:
  - structure: `AccessParent()`, `GetChildrenCount()`, `AccessChild(CString const&)`, `CountVisibleChildren()`,
    `IsChild`, `IsParent`, `CountWidgets()`, `AccessFocusRoot()`.
  - description: `GetWidgetInfo(CUTF8String&)` and `GetDebugInfo(CUTF8String&)` (the game's own debug dump of a
    widget: type, name, position), `GetTooltip()`, `GetTooltipDelayed()`, `AccessTooltipWidget()`,
    `HasAnyTooltipProperties()`.
  - geometry: `CalculateWidgetScreenRect()`, `MapLocalRectToScreenRect`, `AccessWidgetAtScreen(CVector<float, 2>
    const&, bool, bool)`, `IntersectsAt`.
  - action: `SetFocus(PdxGui::EFocusReason)`, `AdvanceFocus(bool)`, `SetTabTarget`, `Show()`, `Hide()`,
    `SetEnabled(bool)`, every event handler (`MouseButtonPressEvent(CPdxGuiMouseEvent*)`, `KeyPressEvent`,
    `TooltipEvent`, ...), `PlayClickSound()`.
- `CPdxGuiTextWidget`: `GetText() const` (virtual), `SetText(CUTF8String const&)`, `GetSelectedText()`,
  `AccessTextTooltip(bool)`, cursor movement (`MoveLeft(bool, bool)` and friends) for edit boxes.
- `CPdxGuiButtonBase`: `OnClick(SKeyModifiers const&)`, `OnRightClick`, `OnDoubleClick`, `SuppressClick`,
  `SetButtonTrigger`.
- `CPdxGuiContext` (the whole GUI of the process):
  - lookup: `AccessWidgetByWidgetId(CString const&)`, `WidgetIdExists`, `IsWidgetIdVisible`, `FindLayerByName`,
    `GetLayerForWidget`, `CalcWidgetPath(CPdxGuiWidget*, CPdxArray<CPdxGuiWidget*, int>&)`.
  - focus and events: `SetFocusWidget(CPdxGuiWidget*, EFocusPolicy, EFocusReason)`, `CanFocusWidget`,
    `SendEvent(CPdxGuiWidget*, CPdxGuiEvent*)`, `AddEventFilter(CPdxGuiEventFilter*)`, `UpdateMouseTarget`.
  - tooltips: `AccessActiveTooltip()`, `AccessTopLevelLockedTooltip()`, `AccessTooltipRootWidget`,
    `AddTooltipCallback`, `AddTooltipWidgetAddedCallback(void const*, std::function<void (CPdxGuiWidget*, int)>
    const&, int)`, `AddTooltipWidgetRemovedCallback`, `ToggleTooltipLock()`, `ClearActiveTooltips()`.
  - other: `CreateTimer(unsigned int, std::function<void (unsigned int)> const&)`, `GetGuiScale()`,
    `GetScreenResolution()`, `UpdateDataProperties()`, `Render()`.
- The console: `CConsole::RunCommandNow(CString const&)`, `BufferCommand`, `AddLine`, `Show`, `IsShown`.
- Data binding: the functions .gui files call (`[Character.GetName]` and the like) are registered through templates
  whose instantiations carry the real function in their name: 14,175 `DelegateFunction<...>::CallFunction<Class,
  signature, &Class::Method, ...>` and 1,268 `DelegateDataModel<...>`. Searching them
  (`sym.py find 'CallFunction<CCharacter,'`) lists what the UI can read from a game object, with exact signatures.
- No accessibility layer exists in the game: no symbol mentions a screen reader, text to speech, NSAccessibility or
  NSSpeechSynthesizer.

## Layout read so far (arm64, 1.21.0; live: unverified)

Read from the disassembly of the named function in brackets. These are the MAC build's offsets: the Windows build's
differ (docs/platforms.md), and both move with patches, so code must not carry them as bare numbers.

- `CString` and `CUTF8String` are libc++ `std::string`: 24 bytes, the top bit of byte 23 set when the text is on the
  heap (pointer at +0, size at +8), otherwise the text is inline and byte 23 is its length [`CString::~CString`].
- `CPdxArray<T, int>`: data pointer at +0, the element count 12 bytes in (an int) [`CountVisibleChildren`].
- `CPdxGuiWidget`:
  - +0xd0, 16-bit flags: 0x2 disabled, 0x8 hidden (0x4 and 0x10 are the widget's own requested state, 0x2 and 0x8
    the effective state after its parents) [`SetDisabledInternal`, `SetHiddenInternal`, `CountVisibleChildren`].
  - +0xe8 parent widget [`AccessParent`].
  - +0xf0 children: pointer to an array of widget pointers; +0xfc their count [`GetChildrenCount`,
    `CountVisibleChildren`].
  - +0x110 scale (float); +0x128 and +0x12c size (floats) [`CalculateWidgetScreenRect`].
  - +0x1b0 the widget's name, a string [`GetWidgetInfo`, which prints "Name: %s"].
  - +0x1e8 pointer to its tooltip text object, null when it has none [`GetTooltip`].
  - +0x388 the widget type as a token id, turned into text by `FindTokenString(int)` [`GetWidgetInfo`, "Type: %s"].
- `CPdxGuiTextWidget`: +0x428 the displayed text [`GetText`, which is two instructions: `this + 0x428`, return].
- `CPdxGuiContext`: +0xe0 the focused widget [`SetFocusWidget`, a first reading].
- Controls (all confirmed in the running game on 2026-11-18 with `probes/ctl.cpp`):
  - `CPdxGuiWidget` +0xc8: the object that draws it, a `CPdxGuiGfxType` [`AccessGfxType`]. For a button with
    `gfxtype = togglepushbuttongfx` (a tab) that is a `CPdxGuiGfxTypeTogglePushButton`, whose +0x254 byte is the
    `down` state [`DetermineFrame`, `SetProperty`]. Nothing in the button itself says it is pressed in.
  - `CPdxGuiButtonBase` +0x8b1 hovered, +0x8b3 pressed (the mouse is down on it) [`DetermineFrame` of the toggle
    gfx type reads both through the widget].
  - `CPdxGuiCheckButton`: +0x8e8 checked, +0x8e9 "toggles itself" (false when `checked` is bound to data, as in
    Settings; then the click callback changes the data and the flag follows) [`SetChecked`, `OnToggle`,
    `PreSetProperties`].
  - `CPdxGuiScrollBar`: floats +0x3f0 value, +0x3f4 min, +0x3f8 max, +0x3fc step, +0x400 page, +0x404 wheel;
    +0x408 direction (0 horizontal, 1 vertical); callback lists +0x390 value changed, +0x3b0 change started, +0x3d0
    change finished [`SetValue`, `SetStepSize`, `SetPageSize`, `SetWheelSize`, `TriggerAction`,
    `OnIncreasedPressed`]. `TriggerAction(EAction)`: 1 and 2 step up and down, 3 and 4 page, 5 and 6 wheel.
    `OnIncreasedPressed()` starts a repeat timer that only `OnReleased()` stops. `SetValueInteract(float)` sets the
    "snap to the end" flag (+0x431) properly and then runs `SetValue`.
  - `CPdxGuiDropdown`: +0x3e8 expanded, +0x400 the chosen cell as two ints (column, row), so +0x404 is the index
    `GetSelectedIndex()` returns [`ToggleExpand`, `ItemSelected`, `GetSelectedIndex`]. `ToggleExpand()` also adds or
    removes an event filter on the GUI context. `ItemSelected(widget, cell)` stores the cell, closes the list and
    runs the selection callbacks; it never reads its widget argument.
  - `CPdxGuiScrollArea::ScrollToWidget(widget, margin)`: the margin is four floats [`ScrollToRect`].
  - `CPdxGuiGridBox` (base of `CPdxGuiFixedGridBox`, the .gui files' `fixedgridbox`), read statically except
    where marked: +0x3d0 the built items (16 bytes each: the slot as two ints, the widget), count +0x3dc
    [`AccessItem`, `GetSlot`]; +0x3e8 the largest slot in use; +0x3f1 `flipdirection`; +0x3fc `maxhorizontalslots`
    (LIVE: 2 for Game Rules) and +0x400 the vertical limit [`SetMaxHorizontalSlots`, `SetMaxVerticalSlots`]; +0x410
    an `SGridBoxDataHandler` (its first member the data model; +0x50 an array of 0x48-byte entries, one per data
    row: the widget when built, an active flag at +0x40) [`GetDataModel`, `SGridBoxDataHandler::DeactivateItem`].
    The handler builds and drops item widgets as the visible slots change (`GetVisibleSlots`): LIVE, 8 children for
    86 rows.
  - `CPdxGuiEditbox` (LIVE): the caret at +0x418 in characters [`SetCursorIndex`]; the text at +0x428. A PASSWORD field (read
    statically 2026-11-18, all three functions whole; not seen live): `SetProperty` stores the .gui property
    `password` (lexer token 0xde, `probes/tok.cpp`) as the byte at +0x5c3; `SetTextInternal` keeps what was typed at
    +0x428 and a copy with every letter replaced by `*` at +0x588; the virtual `GetText` (slot 75) returns the
    starred copy while the byte is set. The mod reads every text through that virtual, so it reads stars. `KeyPressEvent` handles
    Backspace (8) and Delete (0x7f) and the clipboard keys by key code.
  - `CPdxGuiContext`: the widget with keyboard focus at +0xe0 [`SetFocusWidget`]. `CPdxGuiWidget::SetFocus(reason)`
    is `SetFocusWidget(widget, policy 0, reason)`; the game passes reason 6 for a field it focuses itself
    [`CSaveGameWindowBase<CFrontEndView>::Show`].
- Game rules (confirmed live 2026-11-18, `probes/rules.cpp`):
  - `CInterfaceApplication::AccessInterfaceInstancePtr()` (static), `AccessGameRules()` (+0x980): the
    `CJominiGameRulesGui`. In it: +0x60 its window widget [`IsShown`], +0x90 every rule as a `CPdxArray` of
    `CGuiGameRule` (16 bytes) [`AccessSettings`], +0xa8 ironman, +0xb0 the categories, +0xc8 the listed rules as a
    `CPdxArray<CGuiGameRule*>` [`AccessVisibleSettings`], +0xe0 the chosen category [`SelectCategory`].
  - `CGuiGameRule`: the `CGameRule const*`, then the chosen `CGameRuleSetting const*` [`GetRule`, `GetSetting`].
    `Next()` / `Prev()` move the second along the rule's own list and wrap; `Hide()` only hides the window.
  - `CGameRule`: its name in the files at +0x10 (`CString`), its settings at +0x30 (`CPdxArray` of pointers)
    [`CGuiGameRule::Next`]. `CGameRuleSetting`: its name at +0x10, its flags at +0x50 as lexer tokens
    [`CJominiGameRulesGui::HasRuleWithFlag`, which looks a flag up with `CStaticLexer::FindTok`].
  - `GetName()` / `GetDescription()` build "setting_<name>" style keys and run them through
    `PdxDataParseAndLocalize`; they return a `CString` by value (the caller's buffer in x8).
- Read whole on 2026-11-18 (each line of each, with what they tail-call):
  - `CPdxGuiContext::SetFocusWidget(widget, policy, reason)` returns bool. A widget not in the context's list at
    +0x280 is refused when hidden, or when `policy` is non-zero and shares no bit with the widget's +0x148; policy 0
    skips that. Same widget as now: true, nothing sent. Else the old one gets a focus event (through the context's
    filters at +0x238 and its own at +0x130, then its virtual `Event`, slot 14), +0xe0 is set, and the new one gets
    its event. Null is allowed: the old one loses focus and nobody has it.
  - `CStaticLexer::FindTok(CPdxStringView const&)` is static, takes a read lock, returns the token as an int, and
    **12 for a word it does not know** (live: 22398 for `blocks_achievements`, 12 for a made-up word).
  - `SLanguageData::LocalizeStringView` (what `LocalizeStringView` calls with the current language): a hash lookup;
    a missing key returns a null pointer with length 0 and the flag set.
  - `CGfxMasterContext::QueueRenderTask(std::function<void()> const&)` is STATIC and tail-calls
    `CGfxRenderThread::AddTask`, which returns a `CPdxPtr<CGfxTask>` through x8 (a task object of 0x18 bytes from a
    cache, count at +8; the task item holding a copy of the function goes on the render thread's queue under a
    mutex, then a condition variable is signalled). Called on the render thread itself it runs the function at once.
    `CPdxPtr<CGfxTask>::~CPdxPtr()` releases the handle.
  - `NScreenshotHelper::TakeScreenshotTask(CString const&)`: `SavePixelBuffer(path, the master context's back
    buffer, type 1, false)` then a log line. `NGfxTexture::SavePixelBufferData` opens the path as a `CVirtualFile`
    (relative to the user folder; an absolute path fails) and writes with FreeImage; type 1 gave a PNG.
- Localization (confirmed live): `LocalizeStringView(CPdxStringView const&)` returns a `CPdxStringView` (pointer in
  x0, length in the low 40 bits of x1) of the stored text for a key; a `CPdxStringView` is a pointer, a 32-bit
  length and a flag byte [`CGameRuleSetting::GetName` builds one]. `LocalizeString` returns the same as an object.
- Tooltips (confirmed live 2026-11-18, `probes/tag.cpp`):
  - `CPdxGuiTooltipEvent`: the mouse position at +0x14 (two floats), the `CPdxGuiTooltip*` at +0x20
    [`CPdxGuiTextWidget::TooltipEvent`].
  - `CPdxGuiTooltip`: +0x00 and +0x08 counted pointers (the count is at +8 of the object, its release function in
    vtable slot 1), +0x18 the custom tooltip widget, +0x30 a string; `IsEmpty()` is "no widget and no text"
    [`~CPdxGuiTooltip`, `IsEmpty`].
  - `CPdxGuiTextWidget::TooltipEvent`: asks its drawing object for the tag under the mouse
    (`CPdxGuiGfxTypeTextWidget::GetTagForPosition(position, "TOOLTIP", out)`), runs the widget's own callbacks
    (+0x3f0), then `CPdxGuiContext::CallTagTooltipCallbacks(widget, event, tag)`, and only if nothing answered
    treats the tag as a localization expression.
  - `NTagTooltips::TagTooltipCallback(widget, event, tag)`: a table of 87 entries of 0x28 bytes (prefix, handler)
    at `(anonymous namespace)::TooltipCallbacks`; no match falls to `HandleStringTag("DefaultTooltipWidget", ...)`.
  - `CPdxGuiContext`: +0x3a0 the data manager, +0x434 a 16-bit tick advanced once per `UpdateDataProperties()`.
    `UpdateActiveTooltip` shows a tooltip widget with `SetVisible(true, false)` and then
    `CPdxGuiDataManager::UpdateDataProperties(widget, tick)`.
- Vtables (`tools/vtable.py`): `CPdxGuiWidget` has 72 slots; `GetWidgetInfo` is slot 21, `Event` 14, `TooltipEvent`
  49, `Render` 70. `CPdxGuiTextWidget` and `CPdxGuiTextbox` add `SetText` (72) and `GetText` (75), 80 slots.

## Traps found while reading

- Identical code folding: the linker merged every function with the same body into one address. A body that only
  returns is shared by 41,438 names, "return false" by about 3,000. A symbol name therefore does not identify a
  folded address, a hook on one would hit them all, and `xref.py` on one lists callers of all of them. `vtable.py`
  shows only the names that belong to the class when a slot is folded.
- Pointers stored in the file (vtable slots, the GOT) are chained-fixup encoded: the low 36 bits are an offset from
  the image base and the top bit marks an import. A hex dump of a vtable is not a list of addresses; use `vtable.py`
  (or `macho.MachO.pointer`). In memory, after dyld has run, they are ordinary pointers.
- Addresses in every tool are the file's preferred addresses (image base 0x100000000). At run time the image is
  slid: add `_dyld_get_image_vmaddr_slide(0)`.
- Functions split by the optimizer have a second symbol ending in `(.cold.N)` holding the rarely taken part. The
  tools hide them unless asked.
- Xcode's `llvm-objdump` on the 900 MB universal file is slow (minutes) and ignored `--start-address` /
  `--disassemble-symbols` in this session. Use `tools/disasm.py`, which reads the bytes directly and answers in about
  two seconds.
- A tool file must not be named after a standard-library module: `tools/dis.py` would shadow Python's `dis`, which
  other modules import.

## Launch options the game documents itself

`game/_commandline_options.info` lists the executable's command line options (developer features, in Paradox's own
words). The ones that matter for a dev loop:

- `-skip` (skip the startup screen and go straight into a game), `-continuelastsave`, `-loadsave=<name>`,
  `-play=<title>`, `-bookmark=<name>`: reach a known state without touching the menus.
- `-debug_mode` (turns the console on), `-suppress_error_log` (do not pop the error log open in debug mode).
- `-skip_checksum` and `-disable_encyclopedia`: faster startup.
- `-window_title=<text>`, `-vulkan` / `-opengl` / `-dx11` (graphics backend), `-log_framerate`, `-logprefix=`.
- `-run_console_action_main=<command>` and its `_clausewitz` / `_application` variants: run one console command at
  that stage of start-up, then exit. `-command_line_help` prints the registered options.

None tried yet.

## Leads

- The engine has its own controller navigation: `CInputModeHandler::SetGamepadNavigationEnabled(bool)`,
  `SetGamepadNavigationActive(bool)`, `IsGamepadNavigationActive()`, a gamepad cursor mode beside it, and a setting
  `IngameGamepadNavigationSupport` (`CSystemSettings::GetSettingIngameGamepadNavigationSupport()`). 139 symbols
  mention a gamepad, and `CPdxGuiContext::HandleGamepadActionMapping(CGamepadEvent const&)` is where the GUI takes
  controller input. If the game can already move a focus between controls for a controller, that focus is something
  to read and drive before building one. Not read yet.
- 581 .gui files ship under `game/gui`, `jomini/gui` and `clausewitz/gui`; localization for 9 languages under
  `game/localization`.

## Not yet looked at

- The game state side (characters, titles, the map, the date and speed controls): all named, untouched so far.
- The contents of the .gui and localization files: the static half of docs/design-notes.md "Reading a screen".
- The user folder (`~/Documents/Paradox Interactive/Crusader Kings III`: saves, settings, logs, `dlc_load.json`): it
  does not exist until the game first runs here.
- The x86_64 slice (Intel Macs): same source, same names, different offsets are possible.
