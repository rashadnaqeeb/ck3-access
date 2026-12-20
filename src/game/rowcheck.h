#pragma once
// The binding checked in the running game, row by row, in a second: `core rowcheck`. Each line is PASS, FAIL or SKIP
// with what was read, from the rows themselves (every in-game view against its class, the objects the game keeps
// inside others, the localization, the text engine and its lock, the map's tables, the drawing classes' frames, the
// grids, screen positions), not from any window being open: nothing is clicked, nothing opened. What it is for: a
// platform whose rows were carried to a new build (Windows, after a patch) is checked in one call where a walk would
// open every screen. It reads; the text engine and the province tooltip are the only engine calls, both read only.
// Main thread only. A walk is still the proof of the screens; this is the proof of the rows under them.
#include <string>

namespace ck3::game {

// The report, one line per check, then "N pass, N fail, N skip". In a game (the walk save) it checks most; at the
// main menu the in-game rows are SKIP.
std::string rowcheck();

}  // namespace ck3::game
