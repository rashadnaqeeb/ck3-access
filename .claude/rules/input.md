---
paths:
  - "src/game/keys.*"
  - "src/core/input.*"
  - "src/app/app.cpp"
---

# Keys

- `src/game/keys.h`: the SDL event filter, key ownership, keys handed back to the game, dev key pushes.
  `src/core/input.h`: named, rebindable actions in categories, chords, typematic repeat. The default bindings are in
  `src/app/app.cpp`.
- No player-facing "focus mode": who gets the keyboard is decided every frame by the screen stack, never by a toggle
  the player has to press.
- Modifier state should come from the event's own flags, never from our own record of keys held down: in Grimdark,
  Alt+Tab left Alt "held" because its key-up went to another window. `keys.cpp` today also keeps its own held set
  (`g_held`) and has no focus-loss handling; switching app with a modifier down is UNTESTED here.
- Dev key pushes (`ck3.py key`) go through the same SDL queue as real keys; real key presses are still untested by a
  person (`docs/status.md`).
- Every player-facing KEY goes in README.md in the same change that adds or rebinds it, and in CHANGES.md.
- The mod's "Ctrl" is the platform's command modifier (`kModPrimary` in `keys.cpp`): Ctrl on Windows, Command or
  Control on the Mac, where Ctrl+arrows are Mission Control's (the user, 2026-11-20). `Chord::display` says
  "Command" there (`mod.ctrl.macos`). `ck3.py key cmd+down` pushes Command.
