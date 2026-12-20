// The Culture window (`culture_window` in `middle`, game/gui/window_culture.gui; Alt+T, or a culture's name). Known
// by its view, CCultureWindow.
//
// From the picture (2026-12-20, the walk save's Irish): the header ("Irish Culture", Go to player character,
// Close), "Your Culture"; the tabs Traditions and Pillars, and Innovations (with the era); on the first tab the
// ethos (an icon and "Ceremonious"), "Cultural Pillars" (heritage, martial custom, language, aesthetics, each an
// icon and a name, its description in a tooltip), "Traditions" with the count ("5/6") over the tradition cards,
// Reform and Diverge; beside the tabs the culture's head (a portrait, a coat of arms, "Culture Head: You", why).
//
// The model: the culture (the header and who it is), the tabs, the open tab read down its tree (tree_reader.h: a
// pillar or a tradition one row with its tooltip on Space), then the head (a stop of its own).
#include <memory>
#include <string>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"

namespace ck3::app {
namespace {

using game::Widget;

class CultureScreen : public ModelledScreen {
 public:
  CultureScreen() : ModelledScreen("culture", "middle", "culture_window") { known_by({"CCultureWindow"}); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    reader_.begin();
    const Widget tabs = essential(surface.widget, "tabs");
    if (!tabs) return;
    const Widget column = game::parent(tabs);
    b.begin_stop("culture");
    bool past_tabs = false, read_tab = false;
    for (Widget k : game::shown_children(column)) {
      if (k == tabs) {
        b.begin_stop("tabs");
        rows_.add_part(b, tabs);
        b.begin_stop("tab");
        b.set_region(core::Key("cu:top"));   // the rows above the first heading: Ctrl+Down leaves them
        past_tabs = true;
        continue;
      }
      if (!past_tabs) { rows_.add_part(b, k); continue; }
      if (read_tab) {   // what follows the open tab: the culture's head
        b.begin_stop("head");
        rows_.add_part(b, k);
        continue;
      }
      read_tab = true;
      // the traditions are a fixed grid in a scroll area, built only where in view: built whole (six or so)
      for (Widget grid : game::all_where(k, [](Widget w) { return game::is_grid(w); })) game::build_whole(grid);
      reader_.read(b, k);
      reader_.finish(b);
      rows_.add_part(b, k);   // what the reading did not take
    }
  }

 private:
  WindowRows rows_{*this, "cu:"};
  TreeReader reader_{rows_, "cu:"};
};

}  // namespace

void register_culture(core::ScreenManager& screens) { screens.register_screen(std::make_unique<CultureScreen>()); }

}  // namespace ck3::app
