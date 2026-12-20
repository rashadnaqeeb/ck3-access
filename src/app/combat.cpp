// A battle's window (`combat_window` in `top`, game/gui/window_combat.gui; opened by the game when a battle of yours
// starts, or from a battle on the map, CCombatWindow).
//
// From the picture: along the top the bar of both sides' strength, each side's soldiers (and under them those routed)
// either side of the battle's name ("Battle of Desmond"); each commander's portrait with their realm's coat of arms,
// their advantage ("19") and "Attacker" or "Defender"; in the middle the phase, the daily rolls either side of the
// advantage ("-3"), the men-at-arms and the knights of each side; Go to location and Close.
//
// The model: one stop, the battle's name first, then the window down its tree (app/tree_reader.h), each number named
// by its box's tooltip ("Commander Advantage: 19", "Our Routed Soldiers: 0").
#include <memory>
#include <string>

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

class CombatScreen : public ModelledScreen {
 public:
  CombatScreen() : ModelledScreen("combat", "top", "combat_window"), rows_(*this, "cb:"), reader_(rows_, "cb:") {
    known_by({"CCombatWindow"});
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget counters = essential(window, "troop_counters");
    if (!counters) return;
    rows_.begin(surface, current_frame());
    reader_.begin();
    b.begin_stop("battle");
    // the battle's name: the one text of the soldiers' row not in either side's box
    const Widget left = part(counters, "left_soldiers");
    const Widget right = part(counters, "right_soldiers");
    for (Widget t : game::texts_under(counters)) {
      if ((left && game::is_under(t, left)) || (right && game::is_under(t, right))) continue;
      rows_.add(b, rows_.item_of(t), game::speakable(game::raw_text(t)));
      b.note_reference(t);
      break;
    }
    reader_.read(b, window);
    reader_.finish(b);
    rows_.add_part(b, window);   // what the reading did not take
  }

 private:
  WindowRows rows_;
  TreeReader reader_;
};

}  // namespace

void register_combat(core::ScreenManager& screens) { screens.register_screen(std::make_unique<CombatScreen>()); }

}  // namespace ck3::app
