# Notes from the prior CK3 OCR mod (parts and resources)

The earlier OCR mod (agamidae/ck3-ocr) took an approach we are not reusing: a thin
AutoHotkey shim plus a large in-game mod that overrode ~265 vanilla .gui files to relayout
every window as linear, font-stripped text that NVDA's screen review could read top to
bottom. We read the widget tree directly, so its visual restructuring does not transfer.
But it is a useful parts bin and a validated inventory. (Cloned and read 2026-06; not
vendored.)

## Window inventory (a validated checklist)

Its gui/ folder names essentially every window type that matters, which bounds our .gui
mapping and our "what to look for" per screen. Windows it covered: character, court (and
amenities), council, lifestyle/focus; activity in several variants (planner, list, locale,
log, guest list, intent selection); army, county view, artifact details, battle summary,
barbershop, ruler browser; the marriage and declare-war interactions; the HUD (top,
bottom, sidebars, outliner); plus roughly eighty further interaction and frontend files.
Treat this as the screen checklist for the in-game phase. CK3 reuses these windows
structurally, so each maps once and serves every instance.

## Map direction/distance math (reimplement in the DLL)

It built a province coordinate database (per-province pos_x/pos_y, extracted from the map
locators and provinces.psd via its regex) and computed spatial readouts:

- Direction: from the x/y difference between two provinces, a clockwise-from-north
  16-point compass bearing, with a margin factor so a near-diagonal still reads as a
  cardinal (the same cardinal bias Factorio uses). Exposed via a custom-loc
  (province_direction) mapping the bearing integer to north/northeast/.../no_direction.
- Distance and travel time: DistanceTo and DaysTo from a squared-distance script value,
  switching the unit (days vs months) past a threshold.

We reimplement the algorithm in the DLL so it stays patch-neutral and needs no game
files. This is the spatial-conveyance layer for the map epic. Note the map is not all
titles: seas and impassable terrain are real features, a node can have six or more
neighbors, and the full adjacency graph likely comes from extracting CK3's own map data
offline.

## Pagination for long lists

Rather than scroll a visual list it re-paged the underlying data model into fixed chunks
(e.g. vassals five per page) so every entry was reachable as text. Our equivalent is the
BaseTable view rebuilding the full logical list (06-navigation.md); same idea, done in the
reader instead of the game.

## data_binding patterns (only if we ever build the optional companion mod)

Its data_binding macros are a worked reference for the supported scripting surface:
Click(GUI) / Show(GUI) expand to GetScriptedGui(GUI).Execute / .IsShown for triggering
actions; a variable system; the distance/direction script values above. A standalone
scripted-widget window has player and global scope only; to read a specific window's data
you inject a child into that window and inherit its datacontext.

## External resources

- dump_data_types console command: dumps CK3's full GUI data-function library to
  Documents/Paradox Interactive/Crusader Kings III/logs/data_types. The authoritative
  list of what is exposable as text.
- FearLess Cheat Engine CK3 tables: per-patch offsets for the root character plus core
  stats (gold/piety/prestige/dread; gold is fixed-point, value times 2^15).
- CK3 map data files: extractable province definitions and adjacencies, the route to the
  map adjacency graph.
