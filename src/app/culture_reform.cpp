// The culture's reform pickers: Establish Tradition (`add_tradition_window`, game/gui/window_add_tradition.gui; the
// culture window's Establish New Tradition while reforming, and a tradition's replace button; CCultureTraditionAdditionWindow)
// and Replace Pillar (`replace_pillar_window`, window_replace_pillar.gui; a pillar's replace button,
// CCulturePillarReplacementWindow). Both in `windows_layer`, beside the culture window.
//
// From the picture (Establish Tradition): the header; the categories as tabs with their counts ("Realm 22/31"); a
// grid of cards, two to a row, each a picture (a button that selects it, with a glow while selected), its name with
// a warning icon when it cannot be picked, its cost ("5000" after the prestige icon) and how long it takes ("13
// years"); then the total cost once one is selected, Cancel and Establish Tradition. Replace Pillar (or Ethos): the
// same cards without the tabs, the name on the picture, in a flow container.
//
// The model: one stop. The tabs and the rest as the window's rows; each card one choice, "Agrarian, Prestige 5000, 13
// years", chosen while its glow shows, disabled when it cannot be picked, Enter selects it, Space its tooltip (what it
// does, and why it cannot be picked). The grid is built whole, so every card is a row.
#include <memory>
#include <string>
#include <vector>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "game/gui.h"
#include "game/scan.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

class ReformPickScreen : public ModelledScreen {
 public:
  ReformPickScreen(const std::string& key, const std::string& surface, const std::string& view, std::string selection,
                   std::string prefix)
      : ModelledScreen(key, "windows_layer", surface), rows_(*this, prefix), selection_(std::move(selection)) {
    known_by({view});
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget header = essential(window, "header");
    const Widget selection = essential(window, selection_);
    if (!header || !selection) return;
    rows_.begin(surface, current_frame());
    for (Widget grid : game::every_where(selection, game::is_grid)) game::build_whole(grid);

    b.begin_stop("pick");
    rows_.add_part(b, header);
    b.note_reference(header);
    for (Widget k : game::shown_children(game::parent(header))) {
      if (k == header) continue;
      if (k == selection) cards(b, k);
      else rows_.add_part(b, k);   // the tabs; the total cost, Cancel and the confirm
    }
  }

 private:
  // Each card: a button (the picture; a pillar's name is on it) in a box with its other words, in the entry that has
  // its tooltip (a grid's for traditions, a flow container's for pillars).
  void cards(core::GraphBuilder& b, Widget selection) {
    const std::vector<Widget> buttons = game::all_where(selection, [](Widget w) {
      return game::is_button(w) && !game::is_slider(game::parent(w));   // not a scroll bar's arrows
    });
    for (Widget card : buttons) {
      const Widget box = game::parent(card);
      const Widget item = box ? game::parent(box) : nullptr;
      if (!item || item == selection) { rows_.add_part(b, card); continue; }
      std::string label;   // the name, the cost, the time
      for (Widget t : game::texts_under(item)) {
        const std::string s = said(t);
        if (s.empty()) continue;
        if (!label.empty()) label += ", ";
        label += s;
      }
      if (label.empty()) { rows_.add_part(b, item); continue; }
      const Widget glow = Parts::optional(card, "selection_glow");   // a mod's card may draw the choice otherwise
      rows_.add_choice(b, card, glow, item, label, game::path(rows_.surface().widget, item));
      b.note_reference(item);
    }
    rows_.add_part(b, selection);   // what else the part holds
  }

  WindowRows rows_;
  std::string selection_;
};

}  // namespace

void register_culture_reform(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<ReformPickScreen>("add_tradition", "add_tradition_window",
                                                             "CCultureTraditionAdditionWindow", "tradition_selection",
                                                             "at:"));
  screens.register_screen(std::make_unique<ReformPickScreen>("replace_pillar", "replace_pillar_window",
                                                             "CCulturePillarReplacementWindow", "pillar_selection",
                                                             "rp:"));
}

}  // namespace ck3::app
