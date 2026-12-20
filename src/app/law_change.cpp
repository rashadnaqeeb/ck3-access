// The window for changing a law (`law_change_window` in `middle`, game/gui/window_law_change.gui; Enter on a law in
// the Realm window). Known by its view, CLawChangeWindow.
//
// From the picture (2026-12-20, the walk save's succession law): three columns. In the middle the header ("Change
// Succession Laws", Close), tabs when the law has several kinds, "Available Succession Laws", the laws in groups
// under their headings ("Multiple Realm Heirs": Confederate Partition, Partition...; "Single Realm Heir": ...), each a
// button with the law's effects as its tooltip, the chosen one pressed in; the chosen law's effects and description;
// the cost; Cancel and Change law. On the left the powerful vassals who approve, on the right those who do not, each
// with their portrait, realm, opinion and "Approves" or "Opposes", under a heading and a line saying what is needed.
//
// The model: three stops, as the window's rows read them (window_rows.h: a person with their opinion and the words
// in their box, a coat of arms by its tooltip): the laws (each group under its heading: a context and a region), the
// change (the chosen law's description, the cost, the buttons), the vassals (those who approve, then those who
// oppose).
#include <memory>
#include <vector>
#include <string>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "game/text.h"

namespace ck3::app {
namespace {

using game::Widget;

class LawChangeScreen : public ModelledScreen {
 public:
  LawChangeScreen() : ModelledScreen("law_change", "middle", "law_change_window") { known_by({"CLawChangeWindow"}); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    // the middle column holds the tabs (shown or not: a law of one kind has none)
    const Widget tabs = game::find_any(window, "law_change_tabs");   // lint: any (missing() below when absent)
    if (!tabs) { missing("law_change_tabs"); return; }
    const Widget middle = game::parent(tabs);
    const Widget columns = middle ? game::parent(middle) : nullptr;
    if (!columns) { missing("law_change_tabs"); return; }

    b.begin_stop("laws");
    if (!game::hidden(tabs)) rows_.add_part(b, tabs);
    bool laws_read = false;
    for (Widget k : game::shown_children(middle)) {
      if (k == tabs) continue;
      if (!laws_read && game::first_where(k, [](Widget w) { return group_heading(w); })) {
        laws(b, k);   // ends in the "change" stop
        laws_read = true;
        continue;
      }
      rows_.add_part(b, k);
    }

    b.begin_stop("vassals");
    for (Widget column : game::shown_children(columns))
      if (column != middle) vassals(b, column);
  }

 private:
  // A group's heading: a text whose next shown sibling is a grid of buttons (the laws of that group).
  static bool group_heading(Widget t) {
    if (!game::is_text(t)) return false;
    bool after = false;
    for (Widget k : game::shown_children(game::parent(t))) {
      if (k == t) { after = true; continue; }
      if (after) return game::class_name(k) == "CPdxGuiFixedGridBox" &&
                        game::first_where(k, [](Widget w) { return game::is_button(w); });
    }
    return false;
  }

  // A column of vassals: its heading and line, then each vassal by their own entry (the person, and "Approves" or
  // "Opposes" as their caption; read in the whole column, the person's box would be the column, which holds one).
  void vassals(core::GraphBuilder& b, Widget box) {
    auto is_grid = [](Widget w) { return game::class_name(w) == "CPdxGuiFixedGridBox"; };
    for (Widget k : game::shown_children(box)) {
      if (is_grid(k)) {
        for (Widget entry : game::shown_children(k)) rows_.add_part(b, entry);
        b.note_reference(k);
      } else if (game::first_where(k, is_grid)) {
        vassals(b, k);
      } else {
        rows_.add_part(b, k);
      }
    }
  }

  // The laws: each group's heading a context and a region over its laws; anything else as the rows read it (the
  // chosen law's description).
  void laws(core::GraphBuilder& b, Widget box) {
    // what comes before the groups ("Available Succession Laws"), the groups, then the rest in the next stop
    const std::vector<Widget> headings = game::every_where(box, [](Widget w) { return group_heading(w); });
    if (!headings.empty()) {
      std::vector<Widget> down;   // from the box down to the first group
      for (Widget p = game::parent(headings.front()); p && p != box; p = game::parent(p)) down.insert(down.begin(), p);
      for (Widget node : down)
        for (Widget k : game::shown_children(game::parent(node))) {
          if (k == node) break;
          rows_.add_part(b, k);
        }
    }
    for (Widget t : headings) {
      const std::string heading = game::speakable(game::raw_text(t));
      b.note_reference(t);
      b.set_region(core::Key("lc:heading:" + game::path(rows_.surface().widget, t)));
      if (!heading.empty()) b.push_context(heading);
      rows_.add_part(b, game::parent(t));
      if (!heading.empty()) b.pop_context();
    }
    b.set_region(core::Key());
    b.begin_stop("change");
    rows_.add_part(b, box);   // the rest: the chosen law's effects, the cost, the buttons
  }

  WindowRows rows_{*this, "lc:"};
};

}  // namespace

void register_law_change(core::ScreenManager& screens) { screens.register_screen(std::make_unique<LawChangeScreen>()); }

}  // namespace ck3::app
