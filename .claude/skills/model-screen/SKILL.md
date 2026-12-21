---
name: model-screen
description: Modelling one of the game's windows as a screen of its own in src/app (or reworking one), from a picture of it to the finished check against pictures. Use when starting on, finishing or reviewing a modelled screen.
---

# Modelling a screen

The patterns to copy and the rules a screen keeps are in `.claude/rules/screens.md`; the game's interface in
`docs/game-facts.md`. Driving the game is the `dev-loop` skill (it needs the user's go-ahead).

**A screen is modelled from a picture of it and finished against a picture of it** (the user, 2026-11-18).

## Starting

1. `uv run tools/ck3.py shot`, Read the picture, and write down what it shows (what is there, how it is grouped,
   what is prominent, what is selected) BEFORE reading the widget tree or the .gui file. What is large and first on
   screen should be first in the row, what the eye groups should be a group, nothing visible should be missing,
   nothing invisible read. The widget tree's order is not the layout's (a bookmark character's widgets come title,
   difficulty, name, dynasty; the banner shows the name large and the title small beneath).
2. Then `ck3.py tree`, then `tools/gui.py` (`find NAME`, `outline FILE`, `block FILE LINE`, `type NAME`, `loc KEY`,
   `text WORDS`) for the window's .gui.
3. Decide which pattern fits (`.claude/rules/screens.md`, "The patterns to copy"): separate widgets per row
   (Settings), a table (Join Game), a list the game does not build whole (Game Rules), a small dialog.

## Building

4. One .cpp in `src/app/` on `ModelledScreen`, with its own register function, called from `register_screens`
   (`src/app/screens.cpp`). Find rows by the .gui names in their paths, never by position; every part is found
   through `Parts` (`tools/lint.py` fails a bare `game::find`), a `need` or `essential` only for the window's main
   boxes, and a part only some DLC or mod has never is.
5. `ck3.py reload`, then drive it with `ck3.py key` and read back; `ck3.py nav` prints the screen as the mod sees
   it, `core dump` what the scan sees, `core screens` the stack. `core fail_screen KEY` checks that it gives the
   surface back to the fallback.
6. Look at `core status`'s tick cost with the screen open and its longest list showing.

## Finishing

7. Another `shot` in each state the screen has (each tab, a row selected, a list open) beside `ck3.py nav all`,
   checked row by row: every visible thing is read, nothing hidden is, the order and the grouping are the
   picture's, the values and states are the picture's.
8. A line in `tools/walk.py`'s `SCREENS`, `FRONT` or `INGAME` and its key sequences in `tools/replay_cases.json`,
   then `walk.py` (`walk.py ingame` for an in-game screen), read the diff, `record`.
9. `docs/status.md` (the list of modelled screens), README.md for any new key, CHANGES.md, and a devlog entry that
   says which states were compared against pictures.
