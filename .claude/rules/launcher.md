---
paths:
  - "src/launcher/**"
  - "tools/launcher_selftest.py"
  - "tests/launcher_tests.cpp"
---

# The launcher (`src/launcher/`)

- What matters most is that Play leaves the game's files right. What the game reads, and the traps in real Workshop
  descriptors, are in `docs/game-facts.md`, "Mods and DLC at start"; the writing is `plan_launch` and
  `apply_launch` in `model.cpp`. A change there comes with a unit test, and a change to what is written is checked
  in the running game once (the `dev-loop` skill; `debug.log`'s "Mounted Data" lines show what was mounted, in
  order).
- `model.h` and `session.h` are engine-free and platform-free (they may use `core/loc.h` and `core/typeahead.h`);
  the apps (`mac/main.mm`, `win/`) only draw them and pass keys. Every word a window shows is in the "launcher"
  locale table, in all nine languages.
- The files: `dlc_load.json` and `mod/ugc_<id>.mod` (the game's), rewritten on every Play, only when different, by
  write-then-rename; `ck3access/playsets.json` (ours), saved on every change; `ck3access/dlc_load.before.json`, the
  file there before the first Play (empty when there was none), written once. A local mod's descriptor is never
  touched. Paths go through `path_from_utf8` / `path_to_utf8`: on Windows a plain `std::string` path is the ANSI
  code page.
- A user folder can be shared by two machines (this Mac and the VM share Documents): nothing written may hold one
  machine's path for longer than until the next Play on the other.
- `uv run tools/launcher_selftest.py [--win] [-v]` drives the app by its own key events in a made-up world
  (`build/launcher-selftest/`) and checks the transcript and every file. The app's windows never activate and the
  Mac ones are off-screen. AppKit honours Tab, an alert's Return and Escape, and a button's Space only in the key
  window: the app handles Tab and Space itself, and the test's driver presses an alert's button for it.
  **It is not part of `tools/check.sh`** (the user, 2026-11-20: its windows flash across the screen, and most changes
  do not touch the launcher): run it by hand after a change to `src/launcher/`, the launcher's locale, or the core
  files it is built from (`loc`, `typeahead`).
- `CK3ACCESS_LAUNCHER_GAME_DIR`, `_USER_DIR`, `_WORKSHOP_DIR` point the app at another world; `CK3ACCESS_DIR` at
  the loader's folder; `CK3ACCESS_LOCALE_DIR` at `locale/`; `CK3ACCESS_LAUNCHER_START=1` makes a self-test really
  start the game (with the dev variables of `run.sh` in the environment it is muted and unfocused);
  `CK3ACCESS_LAUNCHER_GAME_ARGS` adds arguments to the game's (the VM needs `-dx11`).
