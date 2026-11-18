# Design notes carried from the exploratory phase

Ideas, not plans. None of this is built as a mod; a research spike (`spikes/mac/`) tried the mechanisms marked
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

## Reading a screen

Identity of a widget, in layers: its class (the control type), its name (Paradox names widgets semantically:
`piety_value`, `header_text`), its text, its chain of named ancestors (which window, which group), then the tooltip
for icons and unlabeled things. The shipped .gui files say what each named widget is bound to and what it does;
parsing them on the player's machine gives labels and roles without hand-authoring.

Open choice: start from a generic walk of the whole tree with light per-window hints (the exploratory plan), or
model windows one by one over the same reader (Grimdark's rule: "menus one by one, no crawlers"). The generic walk
has to prove it is not too noisy to play with.

## Navigation and speech

- A cursor that survives the engine rebuilding its widgets: remember an identity (the widget pointer compared but
  never dereferenced later, then window name plus widget name plus row index), re-find it every frame, fall back to
  the nearest survivor.
- Movement along the tree: up and down between siblings, left and right between levels. Tables get their own view
  that rebuilds the full row list from the data, so scrolling and paging do not matter. Tabs are a layer above.
- A handler stack decides each frame who gets a key; the player never toggles a mode.
- One speech chokepoint, messages composed through one builder, never cached game state, never a game pointer or
  graph node held across frames, speech does not interrupt except on focus moves and key feedback.
- Speech goes out through Prism, as in the sibling mods.

## Open decisions for the user

- Language. The exploratory phase chose C++ because a Windows exception guard can survive a bad pointer during
  exploration. That argument is Windows-only; the Mac needs its own guard. Grimdark is C++; Hades 2 Access, which
  already runs on Mac and Windows, is Rust. Recommendation: C++, because nearly all of this mod's native work is
  calling C++ member functions with C++ string and array types.
- Generic walk or window-by-window (above).
- Mod strings in English only (Grimdark) or localizable from the start (Hades 2 Access). CK3 ships in many
  languages and its own text arrives localized.
