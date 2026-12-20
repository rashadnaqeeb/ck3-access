// The Intrigue window (`intrigue_window` in `windows_layer`, game/gui/window_intrigue.gui; F7). Known by its view,
// CIntrigueWindow. build/research/intrigue_factions_military.md (1) has the file read whole.
//
// From the picture (2026-12-20, the walk save's petty king): "Intrigue" over three tabs (Schemes, Hooks and Secrets,
// Puppets). Schemes: "Countermeasure Focuses" over a row of round pictures, the chosen one ringed; the schemes by
// group (Hostile, Personal), each a card: its name, Abandon, its target's portrait and title, the odds and the time
// left; the schemes discovered; "Auto-invite Agents". Hooks and Secrets: hooks held and on you, each a count beside
// a picture of a weak or a strong hook; the secrets. Puppets (By God Alone): a card a kind of puppet.
//
// The model: the tabs, then the tab in the game's order, as the window's rows read it (window_rows.h; a bare number
// named by its box's tooltip, "Weak Hooks You Hold: 0"), but: the countermeasures are radio buttons named by their
// tooltips (the only words for them), the chosen one "selected"; each scheme is a region (`Ctrl+Up`, `Ctrl+Down`).
#include <memory>
#include <string>
#include <vector>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/game_text.h"
#include "core/graph_builder.h"

namespace ck3::app {
namespace {

using game::Widget;

class IntrigueScreen : public ModelledScreen {
 public:
  IntrigueScreen() : ModelledScreen("intrigue", "windows_layer", "intrigue_window") { known_by({"CIntrigueWindow"}); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    tabs_ = part(window, "tabs");
    countermeasures_ = game::find(window, "scheme_countermeasure_icons");   // lint: any (the Schemes tab's only)
    b.begin_stop(tabs_ ? "tabs" : "intrigue");
    read(b, window);
  }

 private:
  bool special(Widget w) const {
    return w == tabs_ || w == countermeasures_ || game::name(w) == "my_own_scheme" || game::name(w) == "known_scheme";
  }

  void read(core::GraphBuilder& b, Widget part) {
    for (Widget k : game::shown_children(part)) {
      if (game::name(k) == "header") { b.note_reference(k); continue; }   // the title and Close
      if (k == tabs_) {
        rows_.add_part(b, k);
        b.begin_stop("intrigue");
      } else if (k == countermeasures_) {
        countermeasures(b, k);
      } else if (game::name(k) == "my_own_scheme" || game::name(k) == "known_scheme") {
        b.set_region(core::Key("ig:" + game::path(rows_.surface().widget, k)));
        scheme(b, k);
        b.set_region(core::Key());
      } else if (game::first_where(k, [this](Widget w) { return special(w); })) {
        read(b, k);
      } else {
        rows_.add_part(b, k);
      }
    }
  }

  // A scheme: as the window's rows read it, but its target's row (their portrait, their opinion) claims only the
  // portrait's own box: the odds and the time left are in the same card, beside it.
  void scheme(core::GraphBuilder& b, Widget card) {
    const std::vector<Widget> people = game::portraits_under(card);
    if (people.size() == 1) {
      const Widget opinion = game::first_where(card, [](Widget w) {
        return game::is_text(w) && core::is_opinion(game::speakable(game::raw_text(w)));
      });
      // the scheme's name and Abandon first, as drawn
      const Widget header = game::find(card, "my_own_scheme_header");   // lint: any (a test: what comes first)
      if (header) rows_.add_part(b, header);
      if (rows_.add_person(b, people.front(), game::parent(people.front()), {}, opinion ? game::parent(opinion) : nullptr) &&
          opinion)
        b.note_reference(opinion);
      // their title's coat of arms, in the portrait's box
      for (Widget coat : game::all_where(card, [](Widget w) { return game::is_coat_of_arms(w); }))
        if (!game::is_under(coat, people.front())) rows_.add_tip(b, coat);
    }
    rows_.add_part(b, card);
  }

  // A countermeasure: a round button whose container's tooltip names it, ringed (an icon beside the button) when it
  // is the one chosen.
  void countermeasures(core::GraphBuilder& b, Widget strip) {
    int index = 0;
    for (Widget entry : game::shown_children(strip)) {
      const Widget button = game::first_where(entry, [](Widget w) { return game::is_button(w); });
      if (!button) continue;
      Widget ring = nullptr;
      for (Widget k : game::children(game::parent(button)))
        if (k != button && game::class_name(k) == "CPdxGuiIcon") { ring = k; break; }
      const Widget holder = rows_.tooltip_holder(entry, 4);
      const std::string label =
          holder ? rows_.nodes().tip_line(game::path(rows_.surface().widget, holder), holder, rows_.frame()) : std::string();
      if (label.empty()) continue;   // a countermeasure the game does not name: the sweep reads its button
      rows_.add_choice(b, button, ring, holder, label, "cm:" + std::to_string(index++));
      b.note_reference(entry);
    }
  }

  Widget tabs_ = nullptr, countermeasures_ = nullptr;
  WindowRows rows_{*this, "ig:"};
};

}  // namespace

void register_intrigue(core::ScreenManager& screens) { screens.register_screen(std::make_unique<IntrigueScreen>()); }

}  // namespace ck3::app
