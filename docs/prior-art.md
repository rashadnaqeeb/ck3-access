# Notes from the prior CK3 OCR mod (parts and resources)

The earlier OCR mod (agamidae/ck3-ocr) took an approach we are not reusing: a thin AutoHotkey shim plus a large
in-game mod that overrode about 265 vanilla .gui files to relayout every window as linear, font-stripped text that
NVDA's screen review could read top to bottom. We read the widget tree directly, so its visual restructuring does not
transfer. But it is a useful parts bin and a validated inventory. (Cloned and read 2026-06; not vendored.) The other
prior attempt, Crimso777's non-OCR mod, also stalled on per-screen authoring.

## Window inventory (a validated checklist)

Its gui/ folder names essentially every window type that matters, which bounds our .gui mapping and our "what to look
for" per screen. Windows it covered: character, court (and amenities), council, lifestyle and focus; activity in
several variants (planner, list, locale, log, guest list, intent selection); army, county view, artifact details,
battle summary, barbershop, ruler browser; the marriage and declare-war interactions; the HUD (top, bottom, sidebars,
outliner); plus roughly eighty further interaction and frontend files. Treat this as the screen checklist for the
in-game phase. CK3 reuses these windows structurally, so each maps once and serves every instance. The C++ side of
each is named in the Mac binary (`sym.py src libgame_interface_ui` lists them by source file).

## Map direction and distance math (reimplement in the mod)

It built a province coordinate database (per-province x and y, extracted from the map locators and provinces image)
and computed spatial readouts:

- Direction: from the x and y difference between two provinces, a clockwise-from-north 16-point compass bearing, with
  a margin factor so a near-diagonal still reads as a cardinal (the same cardinal bias Factorio Access uses).
- Distance and travel time: a squared-distance value, switching the unit (days against months) past a threshold.

We reimplement the algorithm in the mod so it stays patch-neutral. This is the spatial layer for the map epic. Note
the map is not all titles: seas and impassable terrain are real features, a node can have six or more neighbors, and
the full adjacency graph likely comes from CK3's own map data, read offline or (now that they are named) through the
engine's own province and pathfinding functions.

## Pagination for long lists

Rather than scroll a visual list it re-paged the underlying data model into fixed chunks (vassals five per page) so
every entry was reachable as text. Our equivalent is the table reading the full logical list from the
game's data behind it (`src/game/character_list.h`, `game::build_whole` for short lists); same idea, done in the
reader instead of the game.

## data_binding patterns (only if the optional companion mod is ever built)

Its data_binding macros are a worked reference for the supported scripting surface: `Click(GUI)` / `Show(GUI)` expand
to `GetScriptedGui(GUI).Execute` / `.IsShown` for triggering actions; a variable system; the distance and direction
script values above. A standalone scripted-widget window has player and global scope only; to read a specific
window's data you inject a child into that window and inherit its data context.

## External resources

- The `dump_data_types` console command writes CK3's full GUI data-function library to the user folder's
  `logs/data_types`: the game's own list of what is exposable as text. The Mac binary names the same functions with
  their C++ signatures (docs/re_mac_binary.md).
- FearLess Cheat Engine CK3 tables: per-patch Windows offsets for the root character and core stats (gold, piety,
  prestige, dread; gold is fixed-point, value times 2^15). A second, externally maintained source for a few Windows
  locations.
- CK3 map data files: province definitions and adjacencies, readable offline.
