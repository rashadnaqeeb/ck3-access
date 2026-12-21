// Small in-game windows read whole by the shared tree reader (tree_reader.h), one stop each: a panel whose rows the
// reader's shapes already cover, so no model of its own is needed. Each is known by its view.
//
// - The Levies window (`levy_view` in `middle`, game/gui/window_levy.gui; Levies in the Military window): "Levies",
//   Unraised, the soldiers, four combat numbers named by their tooltips ("Damage: 10"), counters, terrain, flavour.
// - A men-at-arms regiment's window (`menatarms_view` in `middle`, game/gui/window_menatarms.gui; a regiment in the
//   Military window): its type, soldiers and size, Increase and Decrease Size, Destroy, its station, maintenance, its
//   combat numbers named, its type, counters, terrain, flavour.
// - A rally point's window (`rally_point_window` in `middle`, game/gui/window_rally_points.gui; a rally point in the
//   Military window or on the map): its name, the local levies and Raise Local Army, all soldiers (levies,
//   men-at-arms, knights, quality), Raise All Here, Raise All Men-at-Arms Here, Move and Remove.
// - An activity's intent (`activity_intent_selection` in `middle`, game/gui/window_activity_planner.gui; Reflection
//   or the like on the activity planner's options page): the host as a person, each intent (the chosen one
//   selected) with its description, the chosen one's description again, Cancel and Confirm.
#include <memory>
#include <string>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"

namespace ck3::app {
namespace {

class SimpleWindowScreen : public ModelledScreen {
 public:
  SimpleWindowScreen(const std::string& key, const std::string& surface, const std::string& view, std::string prefix)
      : ModelledScreen(key, "middle", surface), rows_(*this, prefix), reader_(rows_, prefix) {
    known_by({view});
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    reader_.begin();
    b.begin_stop("window");
    // the header first, as the window's rows read it (its title, Close): the reader would take a title beside a
    // wordless Close as one row
    if (const game::Widget header = Parts::optional(surface.widget, "header")) {   // a window may have none
      rows_.add_part(b, header);
      b.note_reference(header);
    }
    reader_.read(b, surface.widget);
    reader_.finish(b);
    rows_.add_part(b, surface.widget);   // what the reading did not take
  }

 private:
  WindowRows rows_;
  TreeReader reader_;
};

}  // namespace

void register_simple_windows(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<SimpleWindowScreen>("levy", "levy_view", "CLevyView", "lv:"));
  screens.register_screen(std::make_unique<SimpleWindowScreen>("men_at_arms", "menatarms_view", "CMenAtArmsView", "ma:"));
  screens.register_screen(
      std::make_unique<SimpleWindowScreen>("rally_point", "rally_point_window", "CRallyPointWindow", "rp:"));
  screens.register_screen(std::make_unique<SimpleWindowScreen>("activity_intent", "activity_intent_selection",
                                                               "CActivityIntentSelectionWindow", "ai:"));
}

}  // namespace ck3::app
