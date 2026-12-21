---
paths:
  - "src/core/**"
  - "src/app/**"
  - "tests/**"
---

# The UI standard (decided 2026-11-18)

- **Speech is heard in order; a listener cannot skim it** (the user, 2026-11-21 and 2026-11-22). Whatever the
  player needs most often comes first, because the fifth thing said is heard only after the four before it; and
  every word the mod adds is terse ("blind people are not 5 year olds ... terse, effective communication").
  - Order: lead with what the player came for. Where players differ, the player sets it: a place's row on the map
    is its name, then the items of that map's layout in the mod settings (F12, Map tab; `core/map_fields.h`, one per map
    context, each new map context gets one), then its position, then the rest of its tooltip. A pick's row says
    what the pick would do before the realm it is in. Pulling the line that matters to the front of the game's
    tooltip is allowed; rewording it is not.
  - Terse: the fact, not a sentence about it ("Marching", "Nothing above", "river"; not "Order given", "Nothing
    above Munster", "river crossing"). No "you", no restating what the player just did or where they are. Every
    language the same. The GAME'S text is never shortened or reworded: it passes through.
- **The wotr-access standard**, through its C++ form in Grimdark's `src/core`. One `Screen` per game window: an
  activity predicate polled every frame, a layer, and an immediate-mode `Build(GraphBuilder)` that declares the
  window's controls fresh from the live widgets on every render. Focus persists by two-tier `ControlId` (the widget,
  then a structural key). The key graph reconciles after each rebuild, the announcer speaks the path difference
  exactly once per focus change, typeahead is scoped to the focused Tab-stop, tables and tooltips follow its rules,
  and input goes through registered, rebindable actions in categories. A window nobody has modelled yet gets an
  honest fallback screen built from the generic walk, never silence.
- **wotr-access's behaviour is the spec; where Grimdark's core differs, wotr wins.** Grimdark's C++ is the starting
  code for what is identical (graph types, builder, key graph, announcer, type-ahead engine, screen stack).
- Ported from wotr directly, because Grimdark lacks or changed them: the tooltip document reader (Space opens the
  tooltip as navigable rows, links are followable, Escape steps back: `src/Screens/TooltipScreen.cs`,
  `src/UI/Tooltips/`), tables (`src/UI/GraphSheet.cs`), the control library (`src/UI/GraphNodes.cs`), rebindable
  input in categories, localized messages.
- Grimdark's own additions are NOT wanted (the user, 2026-11-18; easy to add later if asked): tooltip line stepping
  on Shift+Up/Down, Ctrl+Tab, repeating the item at a list's edge, Backslash as compare, Delete as drop.
- Grimdark's type-ahead folds accents and case for Latin only: ours is extended to the scripts of the game's nine
  languages (Cyrillic, Greek, fullwidth Latin; `core/typeahead.h`).
- Summary of the standard: `../gdaccess/docs/design-notes-from-wotr.md`; the originals:
  `../wotr-access/src/Screens/Screen.cs`, `ScreenManager.cs`, `src/UI/Graph/`, `src/UI/GraphNavigator.cs`,
  `src/Input/`, `src/Message.cs`.
- One speech chokepoint; messages are composed through one builder; speech does not interrupt except on focus moves
  and immediate key feedback.
