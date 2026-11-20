#pragma once
// The game's text engine: an expression of the .gui language ("[GetPlayer.GetFullNameNoTooltip]") evaluated the way
// the game fills a text widget, for what the interface shows only as a picture (the ruler's portrait) or not at
// all. CALLS THE ENGINE, under the game-state lock (read only), held for the one call: the simulation's data is the
// session thread's (docs/game-facts.md, "Game state and threads"). Main thread only.
#include <string>
#include <string_view>

namespace ck3::game::text {

// Whether this build's binding has the text engine.
bool available();
// The expression's text as the game makes it: formatted source (core/game_text.h cleans it), with the links a
// text carries (`ONCLICK:CHARACTER,38838`). Empty when the engine is not there or the expression names nothing
// (a wrong function name gives an empty string).
std::string evaluate(std::string_view expression);

}  // namespace ck3::game::text
