# Roadmap

The target for the current phase: the main menu as the first fully navigable, clickable,
spoken screen. It is chronologically first, self-contained, and exercises the whole stack
(walk, identify, navigate, click, speak) with no in-game complexity - and the game can sit
at the menu for days while we iterate over the dev server.

## Build order

1. Core/logic split plus the dev server (02-dev-loop.md). Restructure src into core and
   logic; core gets the pump, job queue, SEH guard, HTTP server, module loader, RTTI
   resolver (with the primary-COL fix, 03-facts.md), guarded readers, blackboard. Build
   scripts grow build-logic.sh and build-probe.sh. This comes first because every later
   step iterates through it; the 10-minute reload cycle ends here.
2. First live session: verify /health and /probe against the running game, check
   background presenting (open probe 2), then derive the CPdxGuiWidget base layout with
   probes - children container, parent, name-on-base, visibility, screen rect (open probe
   3). Lock the findings statically afterward into offsets.h.
3. Generic top-down tree walk in logic; /tree endpoint. Resolves the dynamic-text
   question (open probe 4) as a side effect: with real structure we can watch a live
   value's widget instead of heap-scanning.
4. Keyboard interception probe (open probe 1, top risk): can WH_KEYBOARD_LL suppress keys
   against CK3's input reading? Decides the capture design in 05-input.md.
5. Click/hover layer, Approach A (05-input.md): rect to SendInput. Verified over the dev
   server by clicking a menu button and reading the resulting tree.
6. Speech: Prism wired into the core chokepoint, ring buffer behind /speech; the
   MessageBuilder and event-driven announcements in logic (06-navigation.md).
7. Navigation framework MVP over the main menu: cursor, two-tier identity, handler stack,
   arrow/tab movement, activate. The menu has no tables, so the table view can trail.
8. Milestone: main menu fully usable by a blind player with the shipped keys alone -
   launch, navigate every menu item, open settings, start or load a game, all spoken.

In-game windows, the table view, tooltips-on-hover, the map epic, and the optional
companion mod all follow the same patterns afterward; the window inventory in
09-agami-notes.md is the checklist for that phase.

## Standing risks

- Keyboard interception (probe 1): if LL hooks cannot suppress, we hook the engine's
  input read, which is more RE and the riskiest kind of hook. Everything else survives
  either answer.
- Background presenting (probe 2): if Present stops when unfocused, the dev loop needs
  the game foregrounded or a workaround; annoying but not fatal.
- Widget base layout surprises (probe 3): if children live in a nonobvious container
  type, the walk costs more RE. The probe loop makes this exploration cheap.
- Data computed but never rendered: the one genuinely hard category, mitigated three ways
  (read composed widget text; community offset tables for core stats; the optional
  companion mod as last resort). Not relevant to the main menu.
- Event/popup storms in-game: real but later; best handled at the engine's own timing,
  optionally via on_action hooks in a companion mod.

## What is deliberately NOT a problem

- Breadth. CK3 reuses windows structurally (one character window for all characters;
  datacontext supplies the instance), so the framework keys on window name and faces
  roughly twenty to forty window types - a checklist, not a long tail. The generic walk
  gives a navigable readout of any window with no per-screen authoring; per-screen hints
  are polish (04-widgets.md).
- The map. A nested title graph (barony to empire) navigated by hierarchy and neighbors,
  not a tile cursor. Adjacency comes from extracting CK3's own map files offline;
  direction/distance math is reimplemented from the OCR mod (09-agami-notes.md). A later
  epic with a known route, not an unknown.
