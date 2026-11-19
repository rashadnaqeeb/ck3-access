# Design notes carried from the exploratory phase

Ideas, not plans. None of this is built as a mod; research probes (`probes/`) tried the mechanisms marked
"seen live" once each in the running game on 2026-11-18 (docs/devlog.md). They come from the exploratory Windows work (2026-06 to 2026-08), the sibling
mods, and the static reading of the Mac build on 2026-11-18. The original nine planning documents, including the old
roadmap, were retired on 2026-11-18 because they were written for a stripped binary; they are in git history (the
first commit, `docs/01-architecture.md` to `docs/09-agami-notes.md`). When a piece gets built, its real mechanism doc
replaces its section here; a section that turns out wrong is deleted, not kept.

## Why this shape at all

- CK3 gives a mod no way to ask "what is on screen now". Script, .gui and data binding only render outward. A mod
  built on them must hand-author an accessible copy of every screen, which is what stalled both earlier attempts
  (docs/prior-art.md).
- Code inside the game process can walk the live widget tree, read every widget's text and activate widgets
  generically. That covers new and DLC screens with no per-screen work.
- Structured reading instead of OCR: class, name, text and tree position arrive as text, which a blind developer and
  an LLM can build and maintain end to end. OCR needs someone to look at the screen whenever a patch moves the UI.

## What the Mac build's names change

The exploratory design assumed a stripped binary: scan memory for vtable pointers, read members at disassembled
offsets, click by moving the real mouse, take keys with an OS keyboard hook. With names the engine's own functions
are in reach (docs/re_mac_binary.md), and each beats its workaround:

- Find the GUI with `PdxTools::GetGuiContext()` instead of a heap scan. Seen live.
- Read text with the widget's virtual `GetText()`, tooltips with `GetTooltip()`, and compare against the game's own
  `GetWidgetInfo(CUTF8String&)` debug description.
- Activate by delivering the engine's own event (`CPdxGuiContext::SendEvent`) or calling the button's `OnClick`, so
  sounds run and no real cursor moves. `OnClick` seen live on three buttons; it skips the disabled check, and two
  other buttons ignored it, so the event route still needs trying.
- Take keys at SDL's event filter (`SDL_SetEventFilter` can drop an event before the game sees it; SDL is the input
  layer on Windows too) rather than an OS hook. This was the exploratory phase's top unsolved risk.
- Tick from a named engine function rather than a graphics call. Seen live: no hook is needed at all on the Mac,
  because the game's event pump drains the main dispatch queue.
- Get a tooltip by sending the widget the engine's own tooltip event, with no mouse and no waiting. Seen live for
  text tooltips.

Reading stays the default. Every call into the engine is a deliberate, named, guarded choice.

## Pieces

- Loader: permanent. Injected at start. Owns every hook, every thread, the binding of names to locations
  (docs/platforms.md), the tick, a job queue with a fault guard, the speech output, and in dev builds a loopback
  server.
- Core: reloadable, where the mod lives. No hooks, no threads; entry points init, tick, command, shutdown, all on
  the game's thread. Anything it registers with the engine it removes in shutdown.
- Probes: one-shot compiled scraps run once on the game's thread through the dev server, the native stand-in for an
  eval endpoint.
- The reason for the split: the game takes many minutes to load, so a restart is the cost to design away. Grimdark
  and Hades 2 Access both work this way; their loops are the reference (`../gdaccess/tools/gd.py`,
  `../hades2/scripts/dev.sh`).
- An engine-free layer (message building, navigation graph, cursor identity, typeahead) kept apart and unit-tested,
  as Grimdark's `src/core` is.
- Hook as lightly as possible: call or read first, then replace a pointer the engine calls through (an event filter,
  a vtable slot), and patch code only as a last resort.

## UI, language and localization

Decided 2026-11-18 and recorded in `.claude/rules/ui-standard.md` and `.claude/rules/locale.md`: C++; the wotr-access UI standard through Grimdark's C++
core; every mod string localized in CK3's nine languages. What follows are the notes on fitting that standard to
this game; they are proposals until a screen is built.

- A `Screen`'s activity predicate is "this named window is visible": windows exist hidden from the start
  (`jomini_settings_window`, `game_rules`, `login_window`, ...), so it is a flag read on a widget found by name.
  The message box `jomini_message` is this game's generic modal, the counterpart of wotr-access's
  `MessageModalScreen`, on a high layer.
- A `ControlId` is the widget pointer (compared, never dereferenced later) and then a structural key: window name,
  widget name, row index.
- A node's label, state and tooltip come from the live widget each render: text through `GetText` with the markup
  cleaned at the output boundary, the tooltip through the engine's tooltip event, disabled and hidden from the flags.
  `TOOLTIP:` tags inside text become the links of wotr-access's tooltip documents.
- Activating a node presses the widget that owns the `onclick` in the .gui file, which is often an enclosing
  `button_group`, not the visible icon. The screen's author reads the .gui file; that is cheap here because every
  widget is named.
- Identity of a widget, in layers: its class (the control type), its name (Paradox names widgets semantically:
  `piety_value`, `header_text`), its text, its chain of named ancestors, then the tooltip for icons and unlabeled
  things. The fallback screen for an unmodelled window is built from these alone.
- Keys: SDL's event filter decides per event whether the game or the mod gets a key, driven by the top screen's
  input categories (wotr-access's "focus mode" lever is this filter). Typing into a game text field passes
  everything through.
- The mod's language follows the game's `language` setting (`l_english` and so on in `pdx_settings.txt`; find the
  live value in the engine). Use the game's own word wherever a mod string names something the game names.
