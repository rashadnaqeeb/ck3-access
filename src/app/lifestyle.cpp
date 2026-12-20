// The lifestyle window (`character_lifestyle_window` in `middle`, game/gui/window_character_lifestyle.gui), full
// screen, opened from the character window's Lifestyle button or the HUD's. Known by its view,
// CCharacterLifestyleWindow. build/research/lifestyle.md has the file read whole.
//
// From the picture (2026-12-20, the walk save's ruler, no focus chosen): two pages. "Choose Lifestyle": six cards in a
// row (Diplomacy, Martial, Stewardship, Intrigue, Learning, Wandering), each an icon, "12/27 Perks", the name, a
// description, "recommended" words when the education matches. One lifestyle ("Diplomacy Lifestyle"): its six tabs
// as icons along the top with Reset Perks and Close; at the left the lifestyle's description, "Lifestyle Focus",
// "Current: No Focus" and its three focuses; at the top right the experience ("Diplomacy Experience: 0/1000",
// "Diplomacy Perks unlocked: 12/27"); then three perk trees side by side, each a name over nine perks in rows,
// joined by lines; at the bottom left the character's portrait and five skills, numbers beside icons.
//
// The model:
//  - Choose Lifestyle: each lifestyle a row, by its name, then what the card says;
//  - one lifestyle: its tabs (named by their tooltips, the one shown "selected"), Reset Perks and Close; the
//    lifestyle's description, the perks to spend and the experience; the focuses under "Lifestyle Focus"; each
//    perk tree a stop under its name, its perks in the picture's order (row by row, left to right: the game's list
//    order is not the picture's), a perk taken said "unlocked", one that cannot be taken disabled; the skills, each
//    by its name (the five in the .gui's order).
// Every choice (a focus, a perk, Reset Perks) opens one of the game's confirmation dialogs (dialogs.cpp).
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "core/message_builder.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

bool has_digit(const std::string& s) { return std::any_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; }); }

class LifestyleScreen : public ModelledScreen {
 public:
  LifestyleScreen() : ModelledScreen("lifestyle", "middle", "character_lifestyle_window") {
    known_by({"CCharacterLifestyleWindow"});
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    if (const Widget choose = part(window, "lifestyle_selection"); choose && !game::hidden(choose)) {
      choose_page(b, choose);
    } else if (const Widget view = essential(window, "focus_view"); view && !game::hidden(view)) {
      lifestyle_page(b, window, view);
    }
    skills(b, window);
  }

 private:
  // "Choose Lifestyle": a row a lifestyle, its name first (the one text of the card with no number in it).
  void choose_page(core::GraphBuilder& b, Widget choose) {
    b.begin_stop("lifestyles");
    const Widget cards = part(choose, "lifestyles");
    if (!cards) return;
    for (Widget card : game::shown_children(cards)) {
      const Widget button = game::is_button(card) ? card : game::first_where(card, [](Widget w) { return game::is_button(w); });
      if (!button) continue;
      std::string name;
      std::vector<std::string> rest;
      for (Widget t : game::texts_under(card)) {
        std::string s = said(t);
        if (s.empty()) continue;
        if (name.empty() && !has_digit(s)) name = std::move(s);
        else rest.push_back(std::move(s));
      }
      core::MessageBuilder m;
      m.list_item().fragment(name);
      for (const std::string& r : rest) m.list_item().fragment(r);
      rows_.add(b, rows_.item_of(button), m.build());
      b.note_reference(card);
    }
  }

  void lifestyle_page(core::GraphBuilder& b, Widget window, Widget view) {
    // the tabs and Reset Perks: the header bar, its title the screen's name
    b.begin_stop("lifestyles");
    if (const Widget bar = part(view, "header_bar")) {
      if (const Widget tabs = part(bar, "lifestyles")) {
        for (Widget tab : game::shown_children(tabs)) {
          // two buttons in each, one shown: the first to open it, the second the one open now
          int index = 0;
          for (Widget button : game::children(tab)) {
            if (!game::is_button(button)) continue;
            if (!game::hidden(button)) {
              const game::Item item = rows_.item_of(button);
              core::NodeVtablePtr vt = rows_.row(item, rows_.nodes().label(item, rows_.frame()));
              if (index > 0)   // the lifestyle open now: its button is there only while it is
                vt->announcements.push_back(core::controls::selected_part(
                    [button] { return game::is_widget(button) && !game::hidden(button); }));
              b.add_item(rows_.id(item), vt);
              b.note_reference(tab);
              break;
            }
            index++;
          }
        }
      }
      // the title is the screen's name; Reset Perks and Close after the tabs
      if (const Widget title = game::first_where(bar, [](Widget w) { return game::is_text(w); })) b.note_reference(title);
      rows_.add_part(b, bar);
    }
    // the lifestyle: its description (the player's own only), the perks to spend, the experience
    const std::vector<Widget> areas =
        game::all_where(view, [](Widget w) { return game::name(w) == "perk_tree_item_line_area"; });
    const Widget focuses = part(view, "focus_area");
    b.begin_stop("about");
    if (focuses) read_before(b, focuses, view);
    if (!areas.empty()) read_before(b, game::parent(areas.front()), view);
    // the focuses, under their heading
    if (focuses) {
      b.begin_stop("focus");
      Widget heading = nullptr;
      for (Widget k : game::shown_children(focuses))
        if (game::is_text(k)) { heading = k; break; }
      const std::string name = heading ? said(heading) : std::string();
      if (heading) b.note_reference(heading);
      if (!name.empty()) b.push_context(name);
      rows_.add_part(b, focuses);
      if (!name.empty()) b.pop_context();
    }
    // the perk trees: each a stop under its name, its perks in the picture's order
    int tree_index = 0;
    for (Widget area : areas) {
      const Widget tree = game::parent(area);
      b.begin_stop(core::Key("tree" + std::to_string(tree_index++)));
      std::string name;
      for (Widget t : game::texts_under(tree)) {
        if (game::is_under(t, area)) continue;
        name = said(t);
        b.note_reference(t);
        break;
      }
      if (!name.empty()) b.push_context(name);
      perks(b, area);
      if (!name.empty()) b.pop_context();
    }
    parts().expect(window, "perk_tree_item_line_area");
  }

  // What the picture shows just before `w` (above it): the nearest box around `w`, below `top`, with words before
  // it, those of its boxes that come before.
  void read_before(core::GraphBuilder& b, Widget w, Widget top) {
    for (Widget up = w; up && game::parent(up) && up != top; up = game::parent(up)) {
      bool before = false;
      for (Widget k : game::shown_children(game::parent(up))) {
        if (k == up) break;
        if (!game::texts_under(k).empty()) before = true;
      }
      if (!before) continue;
      for (Widget k : game::shown_children(game::parent(up))) {
        if (k == up) break;
        numbers(b, k);
        rows_.add_part(b, k);
      }
      return;
    }
  }

  // A bare number whose meaning is in the tooltip of a box around it (the perks to spend: "Diplomacy Perks
  // Available: +2"): that line, which carries the number too.
  void numbers(core::GraphBuilder& b, Widget box) {
    for (Widget t : game::texts_under(box)) {
      if (!core::is_number(said(t))) continue;
      int depth = 0;
      for (Widget p = game::parent(t); p && depth < 3 && game::is_under(p, box); p = game::parent(p), depth++) {
        const std::string line = rows_.nodes().tip_line(rows_.prefix() + game::path(rows_.surface().widget, p), p, rows_.frame());
        if (line.empty()) continue;
        RowExtras extras;
        extras.tooltip_from = p;
        extras.named_from = line;
        rows_.add(b, rows_.item_of(t), line, extras);
        b.note_reference(t);
        break;
      }
    }
  }

  // A tree's perks, row by row and left to right as drawn.
  void perks(core::GraphBuilder& b, Widget area) {
    struct Perk { Widget shown; std::pair<int, int> at; };
    std::vector<Perk> list;
    for (Widget item : game::shown_children(area)) {
      if (game::name(item) == "connection_lines") { b.note_reference(item); continue; }
      // of the perk's variants (to take, taken, the tree's last), the one shown
      // (the item holds the line's pins in one box and the variants in another)
      Widget shown = nullptr;
      for (Widget box : game::shown_children(item)) {
        if (Parts::optional(box, "top_pin")) continue;   // a test: the pins' box
        for (Widget k : game::shown_children(box)) { shown = k; break; }
        if (shown) break;
      }
      if (!shown) continue;
      const std::pair<int, int> p = game::screen_position(item);
      list.push_back({shown, {p.second, p.first}});
    }
    std::stable_sort(list.begin(), list.end(), [](const Perk& a, const Perk& c) { return a.at < c.at; });
    for (const Perk& perk : list) {
      if (game::is_button(perk.shown)) {
        rows_.add_part(b, perk.shown);
        continue;
      }
      // taken: a picture and a name, not a button; its tooltip on the box
      std::string name;
      Widget text = nullptr;
      for (Widget t : game::texts_under(perk.shown)) {
        name = said(t);
        text = t;
        if (!name.empty()) break;
      }
      if (!text) continue;
      RowExtras extras;
      extras.tooltip_from = perk.shown;
      extras.description = loc::text("perk.unlocked");
      rows_.add(b, rows_.item_of(text), name, extras);
      b.note_reference(perk.shown);
    }
  }

  // The five skills: numbers beside pictures, named by the game in the .gui's order.
  void skills(core::GraphBuilder& b, Widget window) {
    static const char* const kSkills[] = {"diplomacy", "martial", "stewardship", "intrigue", "learning"};
    const std::vector<Widget> values =
        game::every_where(window, [](Widget w) { return game::name(w) == "skill_value" && !game::hidden(w); });
    if (values.empty()) return;
    b.begin_stop("skills");
    for (std::size_t i = 0; i < values.size(); i++) {
      std::string name = i < 5 ? game::localize(std::string("game_concept_") + kSkills[i]) : std::string();
      const std::string value = said(values[i]);
      core::MessageBuilder m;
      if (!name.empty()) m.list_item().fragment(name);
      m.list_item().fragment(value);
      rows_.add(b, rows_.item_of(values[i]), m.build());
    }
    // the portrait beside them is the window's own character
    if (const Widget box = game::parent(game::parent(values.front()))) rows_.add_part(b, box);
  }

  WindowRows rows_{*this, "ls:"};
};

}  // namespace

void register_lifestyle(core::ScreenManager& screens) { screens.register_screen(std::make_unique<LifestyleScreen>()); }

}  // namespace ck3::app
