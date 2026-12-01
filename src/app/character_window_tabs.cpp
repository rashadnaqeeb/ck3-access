// The character window's tabs and the people under them (character_window.h).
#include <cstdlib>
#include <unordered_set>

#include "app/app.h"
#include "app/character_window.h"
#include "core/game_text.h"
#include "core/loc.h"

namespace ck3::app {

using game::Widget;

void CharacterWindowScreen::tabs_stop(core::GraphBuilder& b, Widget window) {
  // Hidden while a full list (Modifiers, Titles, Claims; a relation's Show all) shows in their place.
  const Widget tabs = part(window, "tabs");
  if (!tabs) return;
  // What tells a list's header (character_table.cpp, find): the window's lists have it, hidden or shown.
  parts().expect(window, "sort_order");
  b.begin_stop("tabs");
  b.start_row(core::Key("cw:tabs"));
  std::string chosen;
  for (Widget t : game::shown_children(tabs)) {
    if (!game::is_button(t)) continue;
    game::Item item = rows_.item_of(t);
    item.selected = game::pressed_in(t);
    if (item.selected.value_or(false)) chosen = item.label;
    rows_.add(b, item, item.label);
  }
  b.end_row();
  // The chosen tab's content: the shown sibling after the tab row that holds anything.
  const Widget content = game::parent(tabs);
  bool after = false;
  for (Widget k : game::shown_children(content)) {
    if (k == tabs) { after = true; continue; }
    if (!after) continue;
    const std::vector<CharacterTable::Found> lists = CharacterTable::find(k);
    if (!lists.empty()) {
      table_.emit(b, rows_.surface(), lists.front(), "cw:list", chosen, &parts());
      continue;
    }
    people(b, k);
  }
}

// A tab of people under headings (Family, Relationships): each heading a context and a region, each portrait a
// person, an empty slot's button once per heading ("Find Spouse"), a "show all" button as it is.
void CharacterWindowScreen::people(core::GraphBuilder& b, Widget tab) {
  const int frame = rows_.frame();
  // A group of more people than it shows (Friends with "+2", Children past 7) has a button over its heading that
  // swaps the whole tab for that group alone, all of it, with the same button to go back. The mod does not press it
  // for the player (the tab's other groups would vanish meanwhile): it is the group's last row, "Show all, 9", or
  // "Back" in the group's own view (its widget is named *_expanded).
  const bool expanded = game::first_where(tab, [](Widget w) {
    const std::string n = game::name(w);
    return n.size() > 9 && n.ends_with("_expanded");
  }) != nullptr;
  std::vector<game::Item> items = game::items(tab);
  bool in_group = false;
  std::unordered_set<std::string> slots;   // empty-slot buttons already read under this heading
  std::optional<game::Item> show_all;      // the current group's button, read after its people
  std::optional<game::Item> pending;       // a button seen before its group's heading
  Widget heading_box = nullptr;            // the box of the heading's text, where "+2" (how many more) sits
  int shown = 0, more = 0;
  std::optional<core::ControlId> land;     // where focus goes when the view has just swapped
  std::string heading;
  auto finish_group = [&] {
    if (show_all) {
      std::string label;
      if (expanded) label = game::speakable(game::localize("BACK_LABEL"));
      else label = game::speakable(game::localize("MARKET_WINDOW_SHOW_ALL_GOODS")) + loc::current().punctuation().list +
                   std::to_string(shown + more);
      show_all->selected.reset();
      rows_.add(b, *show_all, label);
      if (!expanded && heading == expanded_heading_) land = rows_.id(*show_all);
      if (expanded) expanded_heading_ = heading;
    }
    show_all.reset();
    shown = more = 0;
    if (in_group) b.pop_context();
    in_group = false;
  };
  for (std::size_t i = 0; i < items.size(); ++i) {
    game::Item& item = items[i];
    item.key = game::path(rows_.surface().widget, item.widget);
    if (item.kind == game::Kind::Text) {
      if (core::is_opinion(item.label)) {   // a portrait's opinion is read with the person; "+2" by a heading is more
        if (heading_box && game::parent(item.widget) == heading_box) more = std::atoi(item.label.c_str() + 1);
        continue;
      }
      // a heading: the group before it ends here, unless its button (which comes before the heading) ended it
      if (!pending) finish_group();
      show_all = pending;
      pending.reset();
      heading_box = game::parent(item.widget);
      heading = item.label;
      b.set_region(core::Key("cw:heading:" + item.key));
      b.push_context(item.label);
      in_group = true;
      slots.clear();
      continue;
    }
    if (game::is_portrait(item.widget)) {
      // An empty slot is a portrait too, whose tooltip says what clicking it does ("Find Spouse"): read once under its
      // heading. People have names of their own.
      std::string first;
      for (const std::string& l : rows_.nodes().tip_lines(item.key, item.widget, frame))
        if (!core::is_opinion(l)) { first = l; break; }
      if (!first.empty() && !slots.insert(first).second) { b.note_reference(item.widget); continue; }
      rows_.add_person(b, item.widget, game::parent(game::parent(item.widget)));
      if (expanded && shown == 0 && !land) land = rows_.id(item);
      ++shown;
      continue;
    }
    if (!item.button) continue;
    // A button beside one person's portrait (their title's coat of arms on the picture) is part of that person, whose
    // name already says the title ("King Brian mac Cennetig of Ireland"): not a person of the group.
    bool beside_portrait = false;
    Widget up = game::parent(item.widget);
    for (int depth = 0; depth < 4 && up && !beside_portrait; ++depth, up = game::parent(up)) {
      const std::size_t people = game::portraits_under(up).size();
      if (people > 1) break;
      beside_portrait = people == 1;
    }
    if (beside_portrait) { b.note_reference(item.widget); continue; }
    const std::string label = rows_.nodes().label(item, frame);
    if (label.empty()) {
      // The button over a heading (its parent also holds the heading's text): the group's show-all, read last.
      const Widget parent = game::parent(item.widget);
      if (parent && game::first_where(parent, [&item](Widget w) {
            return w != item.widget && game::is_text(w) && !game::is_under(w, item.widget);
          })) {
        finish_group();
        pending = item;
      }
      continue;
    }
    if (!slots.insert(label).second) continue;   // one "Find Spouse" per heading
    rows_.add(b, item, label);
  }
  finish_group();
  b.set_region(core::Key());
  // The view swapped (Show all, or Back): focus to its first person, or back to the Show all that was pressed.
  if (expanded != was_expanded_ && land) focus_row(*land);   // a pending request: applied to this render
  was_expanded_ = expanded;
}

}  // namespace ck3::app
