---
paths:
  - "src/core/**"
  - "tests/**"
  - "third_party/**"
---

# The engine-free core (`src/core/`)

- Nothing here may include a game type or a platform header. A change to `src/core/` comes with its test in
  `tests/`, and `cmake --build build/mac --target check` passes before the commit.
- Copied or ported code keeps its origin noted (`third_party/README.md`, `src/core/README.md`), and a change away
  from Grimdark's file is added to the list in `src/core/README.md`.

## The files

- `graph_types.h`, `control_id.h`, `graph_builder.h`, `key_graph.h`, `graph_announcer.h`, `navigator.h`: the
  navigation graph. A screen declares its controls fresh on every render; focus persists by `ControlId`; the
  navigator announces each focus change once, from the path difference.
- `screen.h`: `Screen` (activity predicate, layer, `build`, actions, child screens) and `ScreenManager` (the stack,
  poll and diff). A removed child screen is retired until the next tick, never destroyed on the spot.
- `controls.h`: the control types and node factories (button, toggle, slider, dropdown, tab, radio option, heading,
  text, group). Use these; do not assemble a `NodeVtable` by hand for a control they cover.
- `graph_sheet.h`: tables. `overlay_screens.h`: `ChoiceScreen` (a dropdown's list) and `TooltipScreen` (the tooltip
  as a document of rows and followable links, built by the game layer as a `TooltipDoc`).
- `input.h`: named, rebindable actions in categories (Global, UI, Map, InGame, Windows, Settings), chords, typematic repeat.
- `typeahead.h`: the tiered type-ahead search and its text folding.
- `loc.h`, `message_builder.h`: the mod's words (`.claude/rules/locale.md`).
- `game_text.h`: the game's formatted text made speakable; `TOOLTIP:` tags come out as links.
- `map_tree.h`: the map as a tree of places (children, neighbours, Page Up and Page Down, zoom per level) over a
  `MapSource` (the game's is `src/game/map.h`). `map_fields.h`: what a place's row says and in what order, one
  layout per map context, as the mod settings store it (`LayoutSetting`). `settings.h`: the mod's settings as a
  tree of typed settings with defaults, and their versioned file (after wotr-access's Settings).
