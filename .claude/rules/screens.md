---
paths:
  - "src/app/**"
---

# Screens and the mod's code outside the core

The UI standard is `.claude/rules/ui-standard.md`. **A screen is modelled from a picture of it and finished
against a picture of it** (the user, 2026-11-18): the `model-screen` skill; the game's
interface itself is `docs/game-facts.md` (read it before modelling a screen).

## The three game facts that bite most often

- A `fixedgridbox` builds widgets only for the entries in view (8 of Game Rules' 86): such a list is read from the
  game's data, not from widgets. A `dynamicgridbox` builds them all (the Encyclopedia has 5,801).
- The widget tree's order is not the layout's, and a control's label is often a separate text beside it.
- The game shows a click's effect a frame later: what a node SAYS is read from the game when it is said, never
  captured when the node is built (the navigator speaks a control's state from the render made BEFORE the key
  acted).

## Where things are

- `src/app/core.cpp`: the four entry points and the dev commands. `src/app/app.cpp`: the per-frame order (keys,
  surfaces, screens, input, type-ahead) and the default key bindings. `src/app/speech.h` with `src/mac/speech.cpp`.
- `src/game/gui.h`: the game's widgets behind names. `src/game/scan.h`: surfaces and their rows, generically.
  `src/game/keys.h`: the SDL event filter, key ownership, keys handed back to the game, dev key pushes.
- `src/app/item_nodes.h`: scan rows to graph nodes (click, tooltip on Space, names from tooltips).
- `src/app/surface_screen.h`: the fallback.
- Every screen is registered from `register_screens` (`src/app/screens.cpp`).

## The patterns to copy

- **`src/app/modelled_screen.h`: the base class of every screen modelled on a surface.** It claims the surface, is
  active while it shows, is named by the window's `header_text`, sends Escape to the game, and calls the screen's
  `model(builder, surface)`. **A screen whose window is one of the game's views says so in its constructor,
  `known_by({"CCharacterWindow"})` (`game/views.h`; the class and its EIngameView in the binding): it then finds its
  surface by the game's own object, whatever a mod names the window, and the fallback leaves that window alone.
  A second window it reads: `also_known_by`; whether another view's window shows: `window_shown`, `surface_of`.
  A window the game keeps outside its handlers' lists is known by an id with its path in `game/views.cpp`
  ("settings", "events", "dialogs"...): a new modelled window finds its owner first (`binary-research`). Several
  screens may share one list (the events, the dialogs): each takes the windows it `accepts`, the last takes the rest,
  and a screen that gives up gives back only its own window (`give_back`).**
  **A model finds every part by name through `Parts` (`part`, `part_text`, `need`,
  `essential`; `parts()` for a helper that builds a piece of the window). What a part NOT IN THE WINDOW AT ALL
  (hidden or shown) costs depends on the part (the user, 2026-12-01: a minor change by a mod costs a row, not the
  window): an ESSENTIAL one (`need`, which also waits for one not shown yet, however long; `essential`, which gives
  null for one only hidden now) GIVES THE SURFACE BACK TO THE FALLBACK AT ONCE until it closes; any other (`part`,
  `part_text`, `expect`) is LOST: its row is left out and the rest is read. Use `need` or `essential` only for what
  the model cannot make sense of the window without (the window's main boxes), never for one row's widget. Both
  are logged once and listed in `core screens` (the walk fails on either). `optional_part` is for a part some DLC,
  mod or entry has, said why beside it; `tools/lint.py` fails a bare `game::find` in a modelled screen's file (a
  search that means otherwise says `lint: any` and why). `core fail_screen KEY` makes a screen report a missing
  part, to watch it give up.**
- **THE SWEEP (`ModelledScreen::sweep`): after the model, every control of the screen's surfaces it did not read is
  read in a last stop, "Other", as the fallback reads it**: a control a mod added, or the widget of a part a patch
  renamed. A control counts as read when a node refers to it (`ItemNodes::id`, `ControlId::referenced`), to a widget
  under it or to one above it; a model that accounts for a control without such a node (left out on purpose, read
  into another row, read from the game's data, shown by a child screen) says so with `b.note_reference(widget)`
  (`GraphBuilder::references`). A header's controls (title, Close, Back) and a control with nothing to call it by
  are never swept. In the game as it ships the sweep reads nothing: the replay's log shows "NOT READ BY ITS MODEL"
  for a model that misses a control, and `tools/replay_cases.json` keeps `mod:` cases (`tests/replay/fake_game.h`,
  `mutate`: a widget renamed, removed, added) that replay a mod's change to a screen. A screen with no fallback
  that reads a surface in part (the hub's bars) calls `sweep(...)` itself.
- **The mod's own screens and the HUD's** (ModScreen: Alerts, Messages, Resources, In progress; the hub, the toast,
  the DLC list) have no fallback to give a window to: they build through `build_checked` (modelled_screen.h), with
  the same `Parts`. A part gone puts a first row saying part of the screen could not be read (said once), and the
  rest is read as it can be; logged, and in `core screens` (the walk fails on it). What reads the game with no
  screen (the announcer) uses `report_missing`. A HUD surface is found with `hud_rows::part(layer, name, parts)`.
  A part each entry may lack is `optional` per entry and `expect`ed of the window, once the window has the kind
  (the character window's `is_dead`); a test of which children are entries reports when there are children and
  none passes (the message feed's `header`; an empty feed has one empty child).
- **`src/app/window_rows.h`: the rows of an in-game window** (a widget named by its tooltip, a person from a
  portrait, a resource), and **`src/app/expandable_views.h`: a group whose full list is the game's own view**
  ("+N" opening it in another part of the window). The character window is built from them
  (`character_window.h` says which file holds which stop); a new in-game window uses them rather than copying.
- **`captions` (`src/app/item_nodes.h`): the one rule for a text that names the control beside it** (the text before
  an unnamed field, dropdown or slider; the text after an unnamed check box; its closing colon dropped).
  `nodes_.label(items, i, frame)` gives a row's own text, else its caption, else its tooltip's first line, and
  `captions::is_caption(items, i)` says a text is not a row of its own. Use these, do not write the rule again.
- `src/app/main_menu.cpp`: find rows by the .gui names in their paths, never by position.
- `src/app/settings.cpp`: a window whose rows the game lays out as separate widgets: walk the widgets by the .gui
  names, make each row with `game::describe` and `ItemNodes::node`, and pass what belongs to the row but lives
  elsewhere (the title's tooltip, the value text) as `RowExtras`. `src/app/dropdown_list.h`: the open, wait, list,
  pick sequence for a game dropdown.
- `src/app/join_game.cpp`: a TABLE (rows with the same columns under headings): a `GraphSheet`, the row's button as
  the primary cell carrying the row's readout as extra parts, the other cells as texts, the headings from the
  game's own column buttons.
- `src/app/game_rules.cpp`: a list the game does not build whole: rows made from the game's data
  (`src/game/rules.h`), identified by a key and no widget, each with an `on_reveal` (`core/graph_types.h`) that
  scrolls the game's list to it; `app.cpp` calls the focused row's when focus lands on a row with no widget. A
  table's cells inherit their row's. Never a hook in `app.cpp` for one screen.
- A key that means something only on some screens (an event's number keys) is bound once and answered through
  `app::act_on_current(id)`: the focused screen's `actions()` has it or not. No global pointer to "the screen
  that has focus".
- **The widget searches are in `src/game/scan.h`**: `find`, `find_any`, `first_where`, `all_where` (the outermost
  matches), `every_where` (every match), `texts_under`, `named_under`, `portraits_under`, `is_portrait`,
  `is_coat_of_arms`, `is_portrait_or_coat`, `text_named`, `text_named_any`, `entry_buttons`. Number and opinion
  texts: `core::is_number`, `core::is_opinion`. Add a search there rather than writing one more recursive walk in a
  screen.
- `src/app/dialogs.cpp`: one screen class for every small dialog. `src/app/text_entry.h`: typing into a game text
  field (the field gets the game's focus and the keys; the mod echoes what changed and keeps only Enter, Escape and
  Tab, which end it).

## Rules for screens

- **Small groups are flat, not trees** (the user, 2026-11-18, on Settings): a heading over a few rows is a context
  (read on crossing into the group) and a region (`Ctrl+Up` / `Ctrl+Down` jump between headings), not a node to
  expand. wotr-access's collapsible sections are for its long ones; here they made the player open a tree to find
  one setting. Copy a wotr screen's behaviour only after weighing whether this game's content fits it. **Long groups
  are trees** (the user, 2026-11-20, on Achievements' five groups of 13 to 73): `begin_group` with the screen's own
  set of open groups, closed at first (`src/app/achievements.cpp`).
- **The mod scrolls for the player** (the user, 2026-11-18): a list is scrolled by moving through it, never by a
  scroll button the player has to find and press. Scroll bars and their arrows are not rows
  (`game::scroll_into_view` follows focus from `app.cpp`); a new screen must keep to this.
- **DLC and other mods** (the user, 2026-11-19: the mod "cannot ruin" playing with Workshop mods, and must work with
  any combination of DLC). The mod ships no game file (no .gui, no script, no localization), so it cannot conflict
  with a mod's files or change the checksum; what a DLC or a mod changes is what is on screen, which is read live.
  So: a screen is modelled on the WINDOW (which every DLC and most mods reuse with other data), a part only some DLC
  or mod has is never a `need`, a part a mod renamed or removed costs its row (the sweep reads what took its
  place), a control a mod added is read in "Other" by the sweep, and a window a mod rebuilt (an essential part
  gone) costs its model and gets the fallback. Whether a game is being played is the engine's answer
  (`game::hud::in_game`), never a widget's name.
- **A Tab-stop is named when its first row does not say where Tab came to** (the user, 2026-11-19, "section names"):
  `begin_stop(...).push_context(name)`, the window's own heading when it has one, else a `section.*` key in the
  game's words. Not for a stop of one self-explaining button, nor one whose first row or context is already its
  heading (Character of the Week, Settings' "General"). Audited on every front-end screen 2026-11-19; the
  unnamed stops left are of those kinds (the main menu's small buttons, Game Rules' status and rules, the
  Encyclopedia's search, the dialogs).
- **Wait for a thing, not for a time** (the user, 2026-11-19, after a two-second wait failed in the slow VM): a
  screen that waits for the game names what it waits for and reads it: a part being shown (`waiting`), a flag
  of the game's (`game/frontend.h`: the list of saves read), the game having run a frame of its own
  (`game::frame_passed_since`: a key handed over has been through it). No count of seconds or of the mod's ticks
  stands in for one; the mod is called 30 to 60 times a second and the game draws 10 to 120 frames, so any
  such number is wrong somewhere. A wait with no end of its own ends at the player's first key (the navigator's
  wanted landing: a screen's first stop, or the place the player left, is landed on when it comes, until a key
  is pressed). Not waits, and allowed: a cache's lifetime (a tooltip line asked of the game at most every two
  seconds), the key repeat, and speech's two seconds to shut down.
- A new modelled screen gets a line in `tools/walk.py`'s `SCREENS`, `FRONT` or `INGAME` (a scenario: keys,
  console commands, rows read back), which takes its snapshot, and its key sequences in `tools/replay_cases.json`
  (Tab through its stops, a row's Space, an Enter: what reaches the game is in the replay's "game calls"; a
  `fail:SCREEN` case replays its giving up). `tools/lint.py` fails a registered screen the walk does not read
  (unless `UNWALKED` says why) and a walked one with no cases.
- Every player-facing KEY goes in README.md in the same change that adds or rebinds it.
