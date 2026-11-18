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
