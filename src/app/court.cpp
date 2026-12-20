// The Court window (`court_window` in `windows_layer`, game/gui/window_court.gui and window_court_positions.gui;
// F6). Known by its view, CCourtWindow. build/research/realm_council_court.md (3) has the files read whole.
//
// From the picture (2026-12-20, the walk save's petty king): "Court" over three tabs (Court Positions with the
// number employed, Your Courtiers, Prisoners with their number); on Court Positions the monthly salaries and the
// decision to recruit, then a card a position in rows of three: the employee's portrait (or an empty frame with a
// button to appoint someone), the position's name, the employee's name, their aptitude and salary, and the position's
// tasks as round icons, the active one ringed. Under the mouse a filled card shows three more buttons: Fire, Replace,
// Automate.
//
// The model: the tabs, then the tab's body in the game's order. A position is a region: its name first (the
// position's description on Space); an empty one is that row alone, which appoints ("Personal Physician, No
// Character": Enter opens the game's appoint window; its tasks, which cannot be given, are left out); a filled one then the employee (name, age, relation,
// opinion), their aptitude ("Aptitude: Poor", from its tooltip), their salary, Fire, Replace and Automate (shown
// the way the mouse shows them: CALLS THE ENGINE, the card's `_mouse_hierarchy_enter` state, once each time they are
// found hidden), then the tasks, the active one "selected". The courtiers' list is a table (character_table.h).
// A card is the largest box around a `task_items` list holding no other.
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "app/character_table.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/graph_builder.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

class CourtScreen : public ModelledScreen {
 public:
  CourtScreen() : ModelledScreen("court", "windows_layer", "court_window") { known_by({"CCourtWindow"}); }
  void on_update() override { table_.update(); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    const Widget tab = part(window, "court_positions_tab_button_tutorial_uses_this");
    tabs_ = tab ? game::parent(tab) : nullptr;
    // the positions' lists are short (a dozen): whole, so every position is read
    for (Widget grid : game::every_where(window, [](Widget w) { return game::is_grid(w) && game::name(w) == "court_position_items"; }))
      game::build_whole(grid);
    cards_.clear();
    const auto is_tasks = [](Widget w) { return game::name(w) == "task_items"; };
    for (Widget tasks : game::every_where(window, is_tasks)) {
      if (game::hidden(tasks)) continue;
      Widget card = game::parent(tasks);
      while (card && game::parent(card) && !game::is_grid(game::parent(card)) &&
             game::every_where(game::parent(card), is_tasks).size() == 1)
        card = game::parent(card);
      if (card) cards_.push_back({card, tasks});
    }
    lists_ = CharacterTable::find(window);
    list_index_ = 0;
    b.begin_stop(tabs_ ? "tabs" : "court");
    read(b, window);
  }

 private:
  struct Card { Widget box, tasks; };

  const Card* card_of(Widget w) const {
    for (const Card& c : cards_) if (c.box == w) return &c;
    return nullptr;
  }
  const CharacterTable::Found* list_of(Widget w) const {
    for (const CharacterTable::Found& f : lists_) if ((f.area ? f.area : f.grid) == w) return &f;
    return nullptr;
  }
  bool holds_special(Widget w) const {
    if (tabs_ && game::is_under(tabs_, w)) return true;
    for (const Card& c : cards_) if (game::is_under(c.box, w)) return true;
    for (const CharacterTable::Found& f : lists_) if (game::is_under(f.area ? f.area : f.grid, w)) return true;
    return false;
  }

  void read(core::GraphBuilder& b, Widget part) {
    for (Widget k : game::shown_children(part)) {
      if (game::name(k) == "header") { b.note_reference(k); continue; }   // the title and Close
      if (k == tabs_) {
        rows_.add_part(b, k);
        b.begin_stop("court");
      } else if (const Card* c = card_of(k)) {
        card(b, *c);
      } else if (const CharacterTable::Found* f = list_of(k)) {
        table_.emit(b, rows_.surface(), *f, "ct:list" + std::to_string(list_index_++), {}, &parts());
      } else if (holds_special(k)) {
        read(b, k);
      } else {
        rows_.add_part(b, k);
      }
    }
  }

  void card(core::GraphBuilder& b, const Card& c) {
    b.set_region(core::Key("ct:" + game::path(rows_.surface().widget, c.box)));
    const std::vector<Widget> people = game::portraits_under(c.box);
    const Widget portrait = people.empty() ? nullptr : people.front();
    // the position's name: the first text of the card outside a button
    const Widget name = game::first_where(c.box, [](Widget w) {
      if (!game::is_text(w) || game::hidden(w) || said(w).empty()) return false;
      for (Widget p = game::parent(w); p; p = game::parent(p))
        if (game::is_button(p)) return false;
      return true;
    });
    const std::string position = name ? said(name) : std::string();
    // its description: a tooltip on a box around the name
    Widget description = nullptr;
    for (Widget p = name; p && p != c.box && !description; p = game::parent(p))
      if (!rows_.nodes().tip_line(game::path(rows_.surface().widget, p), p, rows_.frame()).empty()) description = p;
    // an empty position: a button beside the portrait appoints someone
    Widget appoint = nullptr;
    if (portrait)
      for (Widget k : game::shown_children(game::parent(portrait)))
        if (k != portrait && game::is_button(k) && !game::is_portrait(k)) appoint = k;
    if (appoint && name) {
      const std::string nobody = rows_.nodes().tip_line(game::path(rows_.surface().widget, portrait), portrait, rows_.frame());
      RowExtras extras;
      extras.tooltip_from = description;
      rows_.add(b, rows_.item_of(appoint), nobody.empty() ? position : position + ", " + nobody, extras);
      b.note_reference(name);
      b.note_reference(portrait);
    } else {
      if (name) {
        RowExtras extras;
        extras.tooltip_from = description;
        rows_.add(b, rows_.item_of(name), position, extras);
      }
      if (portrait) {
        const Widget opinion =
            game::first_where(c.box, [](Widget w) { return game::is_text(w) && core::is_opinion(said(w)); });
        if (rows_.add_person(b, portrait, game::parent(portrait), {}, opinion ? game::parent(opinion) : nullptr)) {
          if (opinion) b.note_reference(opinion);
          // the employee's name under the position's: the person's row says it
          bool after = false;
          for (Widget k : game::shown_children(game::parent(name))) {
            if (k == name) { after = true; continue; }
            if (after && game::is_text(k)) { b.note_reference(k); break; }
          }
        }
      }
      aptitude(b, c.box, name);
      hover_buttons(b, c.box);
    }
    // an empty position's tasks cannot be given: left out
    if (appoint && name) b.note_reference(c.tasks);
    else tasks(b, c);
    rows_.add_part(b, c.box);
    b.set_region(core::Key());
  }

  // The aptitude ("Poor"): its tooltip's first line says what it is ("Aptitude: Poor"). Then the texts after it in its
  // box (the salary), each as it is: read here, as they would be taken for the caption of the task after them.
  void aptitude(core::GraphBuilder& b, Widget card, Widget name) {
    for (Widget t : game::every_where(card, [](Widget w) { return game::is_text(w) && !game::hidden(w); })) {
      if (t == name || core::is_number(said(t)) || said(t).empty()) continue;
      const std::string tip = rows_.nodes().tip_line(game::path(rows_.surface().widget, t), t, rows_.frame());
      if (tip.empty() || !tip.ends_with(said(t))) continue;   // "Aptitude: Poor" ends with "Poor"
      RowExtras extras;
      extras.named_from = tip;
      rows_.add(b, rows_.item_of(t), tip, extras);
      bool after = false;
      for (Widget k : game::shown_children(game::parent(t))) {
        if (k == t) { after = true; continue; }
        if (after && game::is_text(k) && !said(k).empty()) rows_.add(b, rows_.item_of(k), said(k));
      }
      return;
    }
  }

  // Fire, Replace, Automate: shown only under the mouse.
  void hover_buttons(core::GraphBuilder& b, Widget card) {
    const std::string key = game::path(rows_.surface().widget, card);
    bool hidden = false;
    for (const char* n : {"fire_courtier", "replace_courtier", "automate_position"}) {
      // an empty card, or a mod's, has none
      const Widget w = game::find_any(card, n);   // lint: any (hidden until the mouse is over the card)
      if (!w) continue;
      if (game::hidden(w)) { hidden = true; continue; }
      rows_.add_part(b, w);
    }
    if (!hidden) { revealing_.erase(key); return; }
    if (revealing_.count(key)) return;   // asked already: the game shows them a frame later
    // the card's own state (window_court_positions.gui: `widget_court_position_item`), not the portrait's
    const Widget fire = game::find_any(card, "fire_courtier");   // lint: any (hidden until the mouse is over it)
    for (Widget p = game::parent(fire); p && p != game::parent(card); p = game::parent(p))
      if (!game::is_portrait(p) && game::trigger_state(p, "_mouse_hierarchy_enter")) {
        revealing_.insert(key);
        break;
      }
  }

  // The tasks: round buttons named by their tooltips; the active one has its ring (an icon beside it) shown.
  // Enter toggles a task (`ToggleTaskCmd`).
  void tasks(core::GraphBuilder& b, const Card& c) {
    int index = 0;
    for (Widget entry : game::shown_children(c.tasks)) {
      const Widget button = game::first_where(entry, [](Widget w) { return game::is_button(w); });
      if (!button) continue;
      Widget ring = nullptr;
      for (Widget k : game::children(entry))
        if (k != button && game::class_name(k) == "CPdxGuiIcon") { ring = k; break; }
      const Widget holder = rows_.tooltip_holder(button, 8);
      if (!holder) continue;
      const std::string label = rows_.nodes().tip_line(game::path(rows_.surface().widget, holder), holder, rows_.frame());
      if (label.empty()) continue;
      core::Screen* screen = this;
      auto active = [ring] { return ring && game::is_widget(ring) && !game::hidden(ring); };
      auto vt = controls::choice_option([label] { return label; }, active, [button] {
        if (game::is_widget(button) && !game::disabled(button)) game::click(button);
      });
      vt->announcements.push_back(controls::disabled_part([button] { return !game::is_widget(button) || !game::disabled(button); }));
      vt->on_tooltip = [screen, holder] { ItemNodes::open_tooltip(*screen, holder); };
      vt->announcements.push_back(controls::tooltip_part([holder, label] { return ItemNodes::tooltip_summary(holder, label); }));
      b.add_item(core::ControlId::referenced(button, core::Key("ct:task:" + game::path(rows_.surface().widget, c.box) + ":" +
                                                               std::to_string(index++))),
                 vt);
      b.note_reference(entry);
    }
  }

  Widget tabs_ = nullptr;
  std::vector<Card> cards_;
  std::vector<CharacterTable::Found> lists_;
  int list_index_ = 0;
  std::set<std::string> revealing_;   // cards whose hover buttons were asked for and are not shown yet
  WindowRows rows_{*this, "ct:"};
  CharacterTable table_{*this};
};

}  // namespace

void register_court(core::ScreenManager& screens) { screens.register_screen(std::make_unique<CourtScreen>()); }

}  // namespace ck3::app
