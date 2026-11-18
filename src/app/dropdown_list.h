#pragma once
// A game dropdown's options as the mod's own option list (core::ChoiceScreen). The game only makes a dropdown's
// rows while its list is open, and a frame or so after it opens, so this is a small sequence: open the game's list,
// wait for its rows, show them as the option list, then pick the way a press on a row does (the game closes its
// list itself) or, if the player backs out, close the game's list again. One dropdown at a time.
#include <string>
#include "core/screen.h"
#include "game/scan.h"

namespace ck3::app::dropdown_list {

// CALLS THE ENGINE: starts the sequence for the dropdown at `key` under `surface`. `title` names the option list.
void open(core::Screen& screen, const game::Surface& surface, std::string key, std::string title);
// Once per tick, before the screen manager's.
void tick();
// Forget everything (the core is stopping); a game list still open is closed.
void reset();

}  // namespace ck3::app::dropdown_list
