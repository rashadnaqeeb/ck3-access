#pragma once
// The game rules, read from the object behind the Game Rules window (CJominiGameRulesGui) and not from its
// widgets: the window's list is a grid that builds widgets only for the rules in view (8 of 86 at the main menu).
// What is here is what the window WOULD show for every rule, in its order, with its category filter applied, and
// what its arrows do. Like gui.h, this file's .cpp is the only place that knows where these things sit in the game.
// Game thread only.
#include <string>
#include <vector>

struct Services;

namespace ck3::game::rules {

// Resolves the names this needs. False = off (`error` says why), and everything below returns empty.
bool init(const Services* sv, std::string* error);
bool ready();

struct Rule {
  std::string key;           // the rule's name in the game's files ("difficulty"): its identity
  std::string name;          // the game's formatted text, as a widget would show it
  std::string setting;       // the chosen setting's name
  std::string description;   // what the chosen setting does
  int chosen = -1;           // which of the rule's settings is chosen, from 0
  int options = 0;           // how many it has
  bool blocks_achievements = false;   // the chosen setting turns achievements off
};
// Every rule the window lists now. A choice made here is PENDING, as in the window: it shows at once and takes
// effect when the window's Apply is pressed.
std::vector<Rule> visible();

struct Option {
  std::string name, description;
  bool blocks_achievements = false;
};
// The settings of the rule with that key, in the order the window's arrows step through them.
std::vector<Option> options(const std::string& key);

// CALLS THE ENGINE: makes option `index` the rule's chosen one, by pressing the window's "next" arrow for that rule
// as often as it takes (CGuiGameRule::Next: it only moves the choice along the rule's own list).
void choose(const std::string& key, int index);

}  // namespace ck3::game::rules
