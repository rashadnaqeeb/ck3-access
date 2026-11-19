# Where things stand (2026-11-19)

What works, what is modelled and what nobody has checked yet. Keep this current: a change that makes a line here
false updates it in the same commit. Dated history is in `docs/devlog.md`; this file is only the present.

## Checked by nobody

- **Nobody has LISTENED to the mod.** Every screen was checked by text and picture, driven through `ck3.py key`
  with speech muted. Real key presses (as against keys pushed into the game's SDL queue) and the spoken output of
  anything but the first test line are UNTESTED BY A PERSON.
- No translation has been heard or reviewed by anyone.
- On Windows the lines are taken by NVDA but heard by nobody.
- The review of 2026-11-18 (devlog, "The review") fixed what was structurally weak and left these three.

## The game build

- **The game was patched on 2026-11-19** (Steam build 26622941 to 26757580, both still "1.21.0"; new source
  revisions), and the mod was carried to the new build on both machines the same day: the regression walk
  matches the old build's readings on each, but for what the patch itself changed (the multiplayer checksum,
  one Encyclopedia entry). The Mac verifies both builds; the Windows rows are the new build's only.

## What works

- **The mod runs in the game and reads the main menu.** Loader, reloadable core, speech, the game's language, key
  ownership, the navigation graph, the tooltip reader and activation all work together in the live game.
- Modelled: the main menu (`src/app/main_menu.cpp`), Settings (`src/app/settings.cpp`: tabs, then every
  setting of the page in one flat list, one row each with its name, kind, value and tooltip), Game Rules with its
  Save Preset window (`src/app/game_rules.cpp`: all 86 rules from the game's data), the game's small dialogs
  (`src/app/dialogs.cpp`), Load Game (`src/app/load_game.cpp`), New Game with its tutorial prompt
  (`src/app/new_game.cpp`), the DLC List (`src/app/dlc_list.cpp`), Achievements (`src/app/achievements.cpp`), the
  Encyclopedia (`src/app/encyclopedia.cpp`), Credits (`src/app/credits.cpp`), the Paradox Account window
  (`src/app/account.cpp`; only its logged-in pages seen), Host Game (`src/app/host_game.cpp`; never hosted), Join
  Game (`src/app/join_game.cpp`: the first real table, `core/graph_sheet.h`; never joined), the loading screen
  (`src/app/loading.cpp`: "Loading", then the tip; seen live for a new game only, not for a save loading) and the
  game's start-up ("Loading" until the main menu has settled). New Game, Load Game, Join Game and Host Game name their Tab-stops (sections; the rule is in
  `.claude/rules/screens.md`). Text fields can be
  typed into (`src/app/text_entry.h`).
- Everything else gets the honest fallback (`src/app/surface_screen.h`): each of the game's windows is its own
  screen listing every control and text in the game's order; everything else on screen is one screen with a
  Tab-stop per panel. Seen live through the fallback: Game Rules, the in-game HUD.
- Check boxes, sliders and dropdowns work in every screen, the fallback included; the game's lists are scrolled to
  follow focus.
- The mod waits for things in the game, never for a time (CLAUDE.md): a screen's part shown, the front end's list
  of saves read (Mac only: `game/frontend.h`), a frame of the game's run.
- Known rough edges of the fallback: a control whose label is a separate text is "unlabelled", a window with no
  title text has no name, and a long list shows only the rows the game has built (`docs/game-facts.md`, "A grid
  builds widgets only for what is in view").
- Tooltips: a row's tooltip is read after the row when focus lands on it (last, after the position); Space opens
  it in the reader, where the linked words on a line can be followed, to any depth, Escape stepping back. Seen
  live for game concepts and a government type; the other tag kinds (characters, titles, faiths...) need a running
  game and are untested.
- **DLC and other mods.** Checked with every DLC on (23) and every DLC off on the main menu's screens: all read by
  their own models. One Workshop mod tried on the menus (VIET Events: six more game rules, two more concepts, every
  screen still on its own model). NOT CHECKED: a mod that changes the interface's own files, and anything in-game.
  The rule this follows is in `.claude/rules/screens.md`.
- Windows: runs in the VM, main menu read and operated, gets in as a stand-in winmm.dll, no installer yet
  (`docs/windows-todo.md`).

## Not done

- Key rebinding and its labels; the mod's own settings; anything modelled inside a running game.
- Open research: the engine's own controller navigation.
- `docs/design-notes.md` holds the remaining design ideas; the old planning documents and roadmap were retired.

## Facts about the setup

- The project is MIT licensed (`LICENSE`; the user, 2026-11-18).
- The user's Paradox account is logged in (the first-run prompt was answered Yes on 2026-11-18, at their word).
