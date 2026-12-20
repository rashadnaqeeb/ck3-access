// Create Men-at-Arms Regiment (`menatarmstype_view` in `middle`, game/gui/window_menatarms_type_view.gui; Create
// Men-at-Arms Regiment in the military window, CMenAtArmsTypeView).
//
// From the picture: the header; a list of the kinds of regiment, each a wide button of its picture, its name and its
// cost ("Pikemen", 30 gold, marked when it cannot be afforded). Picking one shows beside the list what it is (its
// stats, what it counters, its size at the start) and a confirm whose words are the cost.
//
// The model: a stop for the kinds, each one row ("Pikemen, Gold 25", "selected" once picked, Space its cost's
// tooltip; Enter presses the button covering the entry, which takes the click: the entry itself has none), and once
// one is picked a stop for what it is, focus going to it. A different kind picked moves focus there again.
#include <memory>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "game/gui.h"
#include "game/scan.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

// The button covering an entry, shown while it takes the click (the game swaps two once a kind is picked): the last
// shown wordless button among the entry's own children, after its words.
Widget covering(Widget entry) {
  if (!game::is_widget(entry)) return nullptr;
  Widget found = nullptr;
  bool words = false;
  for (Widget k : game::shown_children(entry)) {
    if (!game::texts_under(k).empty() || game::is_text(k)) words = true;
    else if (words && game::is_button(k) && game::shown_children(k).empty()) found = k;
  }
  return found;
}

class MenAtArmsTypeScreen : public ModelledScreen {
 public:
  MenAtArmsTypeScreen() : ModelledScreen("men_at_arms_types", "middle", "menatarmstype_view"), rows_(*this, "mt:"), reader_(rows_, "mt:") {
    known_by({"CMenAtArmsTypeView"});
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget header = essential(window, "header");
    const Widget grid = essential(window, "types_grid");
    if (!header || !grid) return;
    rows_.begin(surface, current_frame());
    const Widget picked = part(window, "selected_maa");

    b.begin_stop("types");
    rows_.add_part(b, header);
    b.note_reference(header);
    std::string chosen;
    for (Widget entry : game::shown_children(grid)) {
      if (!game::is_button(entry)) {
        rows_.add_part(b, entry);
        continue;
      }
      std::string label;
      for (Widget t : game::texts_under(entry)) {
        const std::string s = said(t);
        if (!s.empty()) label += (label.empty() ? "" : ", ") + s;
      }
      if (label.empty()) {
        rows_.add_part(b, entry);
        continue;
      }
      if (game::pressed_in(entry).value_or(false)) chosen = label;
      rows_.add_pick(
          b, entry, [entry] { return covering(entry); },
          [this, entry] {
            const Widget c = covering(entry);
            return c ? c : rows_.tooltip_holder(entry, 8);
          },
          label, game::path(window, entry));
    }

    // what the kind is, as a regiment's own window reads it (simple_windows.cpp: the same block of the .gui)
    if (picked && !game::hidden(picked)) {
      b.begin_stop("picked");
      reader_.begin();
      reader_.read(b, picked);
      reader_.finish(b);
      rows_.add_part(b, picked);   // what the reading did not take
    }
    // what a mod adds beside the two
    for (Widget k : game::shown_children(game::parent(grid)))
      if (k != grid) rows_.add_part(b, k);

    if (!chosen.empty() && chosen != chosen_) focus_stop(core::Key("picked"));
    chosen_ = chosen;
  }

 private:
  WindowRows rows_;
  TreeReader reader_;
  std::string chosen_;
};

}  // namespace

void register_men_at_arms_types(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<MenAtArmsTypeScreen>());
}

}  // namespace ck3::app
