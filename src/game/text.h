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
// nest inside it (the lock nests on the thread that holds it). Its room is the module's, not the caller's stack,
// so that `recover` can release a lock whose destructor a fault skipped.
class Locked {
 public:
  Locked();
  ~Locked();
  Locked(const Locked&) = delete;
  Locked& operator=(const Locked&) = delete;
 private:
  int slot_ = -1;
};

// A call into the engine that faults is jumped out of by the loader's guard: the frames in between skip their
// destructors, so a game-state lock taken here stays held, and the thread's current data contexts (set by
// evaluate_in, or by the engine's own code under a call the mod made) point at a stack that is gone, which the
// game's next localization reads (it crashed so on 2026-12-21, a tick after a fault in a tooltip). The core
// brackets each tick and each command with `begun` and `ended`; `recover` (from ck3a_stop, and from a `begun` that
// finds the last bracket still open) releases every lock still held, last first, and puts the current contexts back
// as they were when the bracket began. Main thread.
// begun: true when the thread's current contexts were already set (never seen: between the game's frames they are
// null): something before the bracket left them, a probe that faulted in the engine perhaps.
bool begun();
void ended();
// What it found to put right, for the log ("" when the last bracket ended normally).
std::string recover();

}  // namespace ck3::game::text
