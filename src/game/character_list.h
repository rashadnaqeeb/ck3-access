#pragma once
// The lists of characters the game's windows show (a court, the subjects, a marriage's candidates, Find Character,
// a council seat's candidates...): about fifty windows build one with the same parts (game/gui/shared/lists.gui:
// the sort dropdown, the skill sort buttons, the filter window, `widget_character_list_item`). The grid that shows
// one is a `fixedgridbox`, which builds widgets only for the few entries in view, so the entries are read from the
// data behind it: the list's own sorted entries (CCharacterSelectionList::GetList), the game's sort and filters
// applied, all of them. Like gui.h, this file's .cpp is the only place that knows where they sit. Main thread only.
//
// A character is the simulation's: what is read through one is read under the game-state lock (game/text.h,
// `Locked`), and an entry is held across frames by its character's id, never by a pointer.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "game/gui.h"

namespace ck3::game::character_list {

// Whether this build's binding has what the lists need.
bool available();

struct Entry {
  std::uint32_t id = 0;   // the character's id: the entry's identity
  int index = 0;          // its place in the list, from 0: where the grid shows it
};
// The entries behind `grid` (a grid widget showing a list of characters), in the list's order. Empty when the grid's
// data is not such a list, or while the game is still building it (the grid is hidden then). Reads the list and
// the character database: takes the game-state lock.
std::vector<Entry> entries(Widget grid);
// Whether `grid` shows a list of characters at all (its data model is one), built or not.
bool is_character_grid(Widget grid);

// The live character with this id, or null when there is none. CALL UNDER THE LOCK (text::Locked), and use the
// pointer only inside it.
const void* character(std::uint32_t id);
// The entry's character's opinion of the character the list measures opinion against (the court's owner, the
// player), for the entry of `grid` with this id; empty when the list measures none, or the entry is gone. Takes
// the lock.
std::optional<int> opinion(Widget grid, std::uint32_t id);

// The keys of the sort options of the list behind `grid`, in its sort dropdown's order (`sort_l_age`): localize
// them for their names. Empty when the grid is not such a list.
std::vector<std::string> sort_keys(Widget grid);

// The names of the traits the entry of `grid` with this id shows, in its order, each named for that character (a
// trait's name can depend on gender and faith). Empty when the entry is gone. Takes the lock.
std::vector<std::string> traits(Widget grid, std::uint32_t id);

}  // namespace ck3::game::character_list
