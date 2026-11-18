# What the Windows build still needs

Things done on the Mac that have no Windows counterpart yet. Add an item when a Mac change creates one; remove it
when Windows has it.

- The exit hang (2026-11-18). On the Mac the game faults in `~STooltipHelper` at process exit once a tag tooltip
  widget exists, and hangs in its crash handler; the loader clears the helper's data pointer first
  (`Services::zero_at_exit`, `src/game/gui.cpp`). Find out whether the Windows build does the same. The global has
  no name there: locate it from `STooltipHelper::GetTooltipWidget`, which mentions "gui/shared/cooltip.gui". Give
  the Windows loader the same service.
- Speech only when a line is said aloud (2026-11-18): the Windows speech thread must also make no call into Prism
  while muted or before the first spoken line.
- The game binding (2026-11-18): `src/game/binding.h` is the table; Windows needs its own `game_binding.cpp`
  beside `src/mac/`'s: every function found without a symbol table (docs/platforms.md says how), every offset
  read from Windows code, MSVC's string layout for `live_string` / `guarded_string`, an `is_a` and a `class_key`
  from RTTI, and the vptr of `CPdxGuiTooltipEvent`. Then check the three source-level structs in `binding.h`
  (`StringView`, `TaskPtr`) and `gui.cpp`'s `TooltipEvent` against Windows code, and that a game function taking
  or returning the game's string can be called with MSVC's `std::string`.
- "Is this widget on screen" (2026-11-18): `game::is_widget` uses the destroyed flag, the parent pointer and the
  child array through guarded reads; the Windows loader needs a `read` that cannot fault.
- A failed core is restarted, and the dev server is dev-only (2026-11-18): the Windows loader needs the same
  restart, give-up and two environment words, and no listening socket unless `CK3ACCESS_DEV` is set.
- `tools/layout_check.py` reads the Mac table only; Windows needs its counterpart once it has a table.
