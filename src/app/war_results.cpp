// A war's end (`war_results` in `middle`, game/gui/window_war_results.gui; opened by the game when a war of yours
// ends, CWarResultsWindow).
//
// From the picture: the outcome as the title ("Victory"), the war's name and its dates; the opponent's portrait with
// "Attacker" or "Defender" and their opinion; the opponent's letter, signed, with their house's arms; what the peace
// does in a line ("You gain the contested County."); each side's losses (battle, attrition, characters: numbers
// named only by their tooltips); what the war brought each party; So be it, which dismisses the window.
//
// The model: one stop, the outcome first, then the window down its tree (app/tree_reader.h), as the battle's and the
// siege's windows are read: the losses named by their tooltips ("Battle Losses: 101"), the opponent a person.
#include <memory>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "game/gui.h"
#include "game/scan.h"
#include "game/text.h"

namespace ck3::app {
namespace {

using game::Widget;

class WarResultsScreen : public ModelledScreen {
 public:
  WarResultsScreen() : ModelledScreen("war_results", "middle", "war_results"), rows_(*this, "wr:"), reader_(rows_, "wr:") {
    known_by({"CWarResultsWindow"});
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget results = essential(window, "results");
    if (!results) return;
    rows_.begin(surface, current_frame());
    reader_.begin();
    b.begin_stop("results");
    // the header: the outcome first ("Victory"; the .gui names it "outcome", its header's own name wins), then its
    // Minimize button
    if (const Widget header = part(window, "header")) {
      if (const Widget outcome = part(header, "header_text")) {
        rows_.add(b, rows_.item_of(outcome), game::speakable(game::raw_text(outcome)));
        b.note_reference(outcome);
      }
      rows_.add_part(b, header);
      b.note_reference(header);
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

void register_war_results(core::ScreenManager& screens) { screens.register_screen(std::make_unique<WarResultsScreen>()); }

}  // namespace ck3::app
