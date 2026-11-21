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
- Every player-facing KEY goes in README.md in the same change that adds or rebinds it, and in CHANGES.md
  (`tools/lint.py` fails a bound key README.md does not name, and README.md changed without CHANGES.md).
- **Ctrl is Ctrl on the Mac too; Command stands in for it ONLY with the arrows** (the user, 2026-11-20: "otherwise
  we would want ctrl q which would become cmd q and break"). Command with any other key is `KeySource::other()`,
  which matches no chord. `keys.cpp`, `mods_of`. `ck3.py key cmd+down` pushes Command.
- The in-game keys (`src/app/ingame.cpp`): `Global` actions are kept from the game even while a game text field is
  typed into (the mod's screens), `InGame` ones only otherwise (time, the Ctrl window keys); both only in a game
  (`keys::set_reserved`, from `ingame::update_keys`). In a game, F1 to F12 and Alt keys reach the game even while
  the mod owns the keyboard (`keys::set_game_keys`): the game's own window keys. No bare letters, ever (type-ahead).
