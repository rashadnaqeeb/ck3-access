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
// The same with CHARACTER bound to `character` (a live CCharacter, found under the lock by the caller's own means:
// game/character_list.h): "[CHARACTER.GetUINameNoTooltip]". Null = the same as evaluate().
// `scope` names the binding as the expression spells it: "CHARACTER" (the .gui's), or "Character" (the localization's
// own texts: "[Character.GetDeathReason]"); nine letters, as the game's function is made for.
std::string evaluate_for(const void* character, std::string_view expression, const char* scope = "CHARACTER");
// The expression in the data contexts of `widget` (a widget found by walking down from the root THIS tick: a
// context is a pointer the widget was given at its last update), as the game would evaluate it in a text of that
// widget: "[DistrictType.GetName]" on a district's button in Construct New District. Empty where the binding lacks
// it (Windows until it is found), or the expression names a context the widget's chain lacks (the game then writes
// a line to its error log: never ask per frame for something that fails).
std::string evaluate_in(void* widget, std::string_view expression);
// For a caller that evaluates many expressions in one go: the lock taken once around all of them. The calls above
// nest inside it (the lock nests on the thread that holds it).
class Locked {
 public:
  Locked();
  ~Locked();
  Locked(const Locked&) = delete;
  Locked& operator=(const Locked&) = delete;
 private:
  alignas(16) unsigned char room_[0x48] = {};
  bool held_ = false;
};

}  // namespace ck3::game::text
