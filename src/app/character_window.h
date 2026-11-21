#pragma once
// The character window (`character_window` in the `middle` layer; game/gui/window_character.gui), F1 for the
// player's own character and the window every character opens in. Inside the character window's files only:
//   character_window.cpp        the screen: its life, the model, the memories and the kill list as its last stops,
//                               the actions
//   character_window_stops.cpp  the character stop and the realm stop
//   character_window_tabs.cpp   the tabs and the people under them
// Its rows are made by WindowRows (window_rows.h) and its full lists by ExpandableViews (expandable_views.h), which
// any window can use.
//
// From the picture (2026-11-20, the player's ruler, Family tab): at the top the portrait, with the spouse (or "Find
// Spouse") beside it and the heir in a small portrait at the right; under it the name with the age and "This is you";
// a row of trait icons; the skills as numbers under small icons (diplomacy, martial, stewardship, intrigue, learning,
// then prowess and dread), the faith and the culture; the house's coat of arms. Then the realm: gold, prestige,
// piety, domain, soldiers; the primary title's coat of arms with its name and "Feudal Realm"; "3 Titles" and "1
// Claim" with small coats of arms. Then four tabs (Family 7, Relationships 0, Courtiers 18, Subjects 4) and the
// chosen tab: portraits under headings (Parents, Grandparents, Secondary Spouses, Children, Siblings), or the
// courtiers' list.
//
// Four Tab-stops (the user, 2026-11-20):
//  - Character: the character (name and age, then how they relate to you), the people around them (spouse, heir,
//    liege...), the traits (a closed group), the skills on one row, faith, culture, house, the modifiers (a group).
//  - Realm: the resources, the primary title and government, the titles and the claims (closed groups).
//  - The tabs: the tab buttons, then the chosen tab: people under their headings (each a region), or a list of
//    characters as a table (app/character_table.h).
//  - Actions: the window's own buttons (customize, memories, lifestyle, inventory, kill list, pin, close...).
// A person reads "name, age", then how they relate to you, then their opinion: Enter opens their character,
// Backspace their interactions (the portrait's right-click), Space their tooltip.
#include <optional>
#include <string>
#include <vector>

#include "app/character_table.h"
#include "app/expandable_views.h"
#include "app/memories.h"
#include "app/modelled_screen.h"
#include "app/window_rows.h"

namespace ck3::app {

class CharacterWindowScreen : public ModelledScreen {
 public:
  CharacterWindowScreen();
  core::Key initial_focus_stop() const override { return core::Key("character"); }
  // The window has no title of its own: it is the character's, whose name is its first row.
  std::string screen_name() const override;
  void on_update() override;
  // Escape in the memories or the kill list closes them (their own Close), and focus goes back to their button;
  // elsewhere it is the game's (the window closes).
  std::vector<core::ScreenAction> actions() override;
  // Tab from the realm with a full list open: the tabs, the next stop, are hidden under it, so Tab would pass them.
  bool before_tab(int step) override;
  // The window closed: the game forgets its full lists, and so do these groups.
  void on_pop() override;
  void model(core::GraphBuilder& b, const game::Surface& surface) override;

 private:
  // character_window_stops.cpp
  void character_stop(core::GraphBuilder& b, game::Widget window, game::Widget main, game::Widget info);
  void skills_row(core::GraphBuilder& b, game::Widget info);
  void realm_stop(core::GraphBuilder& b, game::Widget window);
  void titles_group(core::GraphBuilder& b, game::Widget window, game::Widget box, const std::string& key, std::string_view coat);
  void diplomacy_group(core::GraphBuilder& b, game::Widget window, game::Widget realm);
  void add_diplomacy_entry(core::GraphBuilder& b, game::Widget entry);
  // The button that opens and closes a group's full list, and the list's view, found again (ExpandableViews).
  game::Widget toggle_of(const std::string& key);
  game::Widget view_of(const std::string& key);
  // character_window_tabs.cpp
  void tabs_stop(core::GraphBuilder& b, game::Widget window);
  void people(core::GraphBuilder& b, game::Widget tab);
  // character_window.cpp
  void actions_stop(core::GraphBuilder& b, game::Widget window, game::Widget main);
  void memories_stop(core::GraphBuilder& b);
  void kills_stop(core::GraphBuilder& b);
  static game::Surface kills_surface();

  WindowRows rows_{*this, "cw:"};
  ExpandableViews views_;
  CharacterTable table_{*this};
  std::string shown_, said_;                  // the character shown in the last render, and the one focus went to
  std::optional<core::ControlId> main_id_;    // their row
  bool renamed_ = false;                      // this render shows another character: focus goes to their name
  bool revealing_ = false;                    // the portrait's hover state has been run and the buttons not shown yet
  bool was_expanded_ = false;                 // the tab showed one group alone (Show all) in the last render
  std::string expanded_heading_;              // that group's heading
  bool tabs_next_ = false;                    // Tab was pressed in the realm with a list open: focus goes to the tabs
  MemoriesPart memories_{*this};
  bool memories_shown_ = false;               // the memories window showed in the last render
  std::string memories_title_;                // whose memories they were then
  bool memories_pressed_ = false;             // the Memories button was pressed: focus goes to the first memory
  bool in_memories_ = false, was_in_memories_ = false;   // focus is (was, at the last render) in the memories
  std::optional<core::ControlId> memories_button_;
  CharacterTable kills_table_{*this};
  bool kills_shown_ = false, kills_pressed_ = false, in_kills_ = false, was_in_kills_ = false;
  std::optional<core::ControlId> kills_button_;
};

}  // namespace ck3::app
