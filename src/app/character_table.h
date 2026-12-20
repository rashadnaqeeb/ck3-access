#pragma once
// A list of characters, read as a table, wherever the game shows one: a court, a ruler's subjects, the candidates of
// Arrange Marriage, Find Character, a council seat's candidates... (about fifty windows build one from the same
// parts: game/character_list.h). The modelled screens use it, and so does the fallback, so a window nobody has
// modelled still reads its list this way.
//
// From the pictures (the Courtiers tab, Arrange Marriage): above the list a filter button, "Sort by:" with a
// dropdown, a button for the order, and five small skill icons that sort by that skill; the list, one character to
// an entry, with a portrait, the name, the age, a relation ("Your Aunt"), five skill numbers, opinion, faith,
// culture, house, traits; under it, sometimes, a count ("468 of 521 Characters").
//
// The table (after Civ V Access's BaseTable and wotr-access's tables, the user, 2026-11-20): the list's controls
// first, then a row of column headings, then one row per character. Down the first column reads each character
// whole (name, age, relation, opinion); Left and Right step through the columns, each named as focus enters it; Up
// from the first row reaches the headings, where Enter on a skill sorts by it through the game's own sort button.
// Type-ahead matches names. Every character the list holds is a row, read from the list's data, not only the few
// the game has built widgets for; the game's list scrolls to follow focus. Enter does what clicking the entry does,
// Backspace the portrait's right-click (the interaction menu), Space the portrait's tooltip.
#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "app/item_nodes.h"
#include "core/control_id.h"
#include "core/graph_builder.h"
#include "core/screen.h"
#include "game/scan.h"

namespace ck3::app {

class Parts;   // modelled_screen.h

class CharacterTable {
 public:
  explicit CharacterTable(core::Screen& screen);
  ~CharacterTable();
  CharacterTable(const CharacterTable&) = delete;
  CharacterTable& operator=(const CharacterTable&) = delete;

  // A list of characters on screen: the part of the window that is the list's (its controls, the list, its
  // count), and the grid that shows it.
  // `standard`: the area is the lists.gui header's (it holds the sort order button), whose sort dropdown and skill
  // buttons the table reads.
  struct Found { game::Widget area = nullptr, grid = nullptr, count = nullptr, filters = nullptr; bool standard = false; };
  // The lists of characters at or under `w`, in the game's order.
  static std::vector<Found> find(game::Widget w);

  // Declares list `f`, a part of `surface`, into the stop being built: a region of its controls, then the table.
  // `key` names it among the screen's controls (stable across renders). Rows of `skip` are left out of the
  // controls (a modelled screen that reads them itself). Call on every render of the screen.
  // `title` names the table when the game shows no count under the list (a court: the tab's name).
  // `parts`: a modelled window's (Parts, modelled_screen.h), for a standard list: its sort dropdown and its skill
  // buttons gone are missing parts. The fallback passes none.
  void emit(core::GraphBuilder& b, const game::Surface& surface, const Found& f, const std::string& key,
            const std::string& title = {}, Parts* parts = nullptr);

  // The table's first character's row, as of the last emit (a screen that lands focus there when the list opens).
  std::optional<core::ControlId> first_row() const;

  // Once a tick, from the owning screen's on_update: the list's filter window, when the game shows it, opens as a
  // dialog over the screen (a child screen; it closes itself when the game hides the window).
  void update();

  // Whether a row of the screen is the area's (the fallback leaves those to the table).
  static bool under(const Found& f, game::Widget w);

 private:
  std::string cell(std::uint32_t id, int column);
  game::Widget grid_now() const;
  game::Widget area_now() const;
  game::Widget built(std::uint32_t id) const;
  void scroll_to(std::uint32_t id) const;
  void act(std::uint32_t id, int how);   // 0 Enter, 1 Backspace, 2 Space; the entry's action: 3 Enter, 4 Space
  std::string action(std::uint32_t id);   // the words of the entry's action, when it is built and has one
  bool action_enabled(std::uint32_t id);
  bool sorted_by_option(const std::string& name) const;
  void sort_step(game::Widget area);

  core::Screen& screen_;
  ItemNodes nodes_;
  std::string key_;
  game::Surface surface_;
  std::string area_path_, grid_path_;
  std::vector<std::uint32_t> ids_;   // the list's characters in its order, as of the last render
  struct Cached { std::string text; std::chrono::steady_clock::time_point at; int generation; };
  std::map<std::pair<std::uint32_t, int>, Cached> cache_;
  struct Pending { std::uint32_t id = 0; int how = 0; bool set = false; };
  Pending pending_;
  int pending_sort_ = -1;            // a sort option to pick in the game's dropdown, over the next renders
  bool sort_opened_ = false;         // the dropdown was opened for it
  std::string filters_path_;        // the filter window, as of the last render that found it showing
  bool actions_ = false;            // its entries have an action of their own: the last column
  bool kills_ = false;              // a kill list: how each died in place of age, relation and opinion
  std::string death_text_;          // the list's words for a death, its keys put in
};

}  // namespace ck3::app
