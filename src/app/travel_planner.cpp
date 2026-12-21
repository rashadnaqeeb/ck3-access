// The travel planner (`travel_planner_window` in `middle`, game/gui/window_travel_planner.gui; opened when the
// player's character is about to travel: a decision that sends them somewhere, an activity, CTravelPlannerWindow).
//
// From the picture (2026-12-21, the walk save, Visit a Silk Road Market toward Tabriz): "Travel" over the
// destination ("Travel Destination: Tabriz") and Change Destination; the entourage ("0 in Entourage", opening its
// list); the caravan master's slot (Appoint Caravan Master); the travel options (two slots, Select Travel Option,
// and their cost); speed ("111%", the total travel time) and safety ("3", the remaining dangers on the route, each a
// picture and a number); Customize Route; then the estimated arrival, the cost and Start Traveling.
//
// The model: one stop, the header, then the window down its tree (app/tree_reader.h): a number named by the word
// beside it or by its picture's tooltip, the caravan master's empty slot by its tooltip, a travel option's slot by
// the words beside its button, a chosen option by its name and cost with its remove button after it.
#include <memory>
#include <string>
#include <vector>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "core/message_builder.h"
#include "game/gui.h"
#include "game/scan.h"
#include "game/text.h"

namespace ck3::app {
namespace {

using game::Widget;

class TravelPlannerScreen : public ModelledScreen {
 public:
  TravelPlannerScreen()
      : ModelledScreen("travel_planner", "middle", "travel_planner_window"), rows_(*this, "tp:"), reader_(rows_, "tp:") {
    known_by({"CTravelPlannerWindow"});
    reader_.read_own = [this](core::GraphBuilder& b, Widget box) { return slot(b, box) || chosen(b, box); };
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget content = essential(window, "window_content");
    if (!content) return;
    rows_.begin(surface, current_frame());
    reader_.begin();
    b.begin_stop("travel");
    if (const Widget header = part(content, "header")) {   // "Travel" and Close
      rows_.add_part(b, header);
      b.note_reference(header);
    }
    reader_.read(b, window);
    reader_.finish(b);
    rows_.add_part(b, window);   // what the reading did not take
  }

 private:
  // A travel option's slot: a button with no words of its own and its caption beside it ("Select Travel Option", or
  // the option chosen): one row, the caption the button's name.
  bool slot(core::GraphBuilder& b, Widget box) {
    const std::vector<Widget> kids = game::shown_children(box);
    if (kids.size() != 2 || !game::is_button(kids[0]) || !game::is_text(kids[1])) return false;
    for (Widget t : game::texts_under(kids[0]))
      if (!game::speakable(game::raw_text(t)).empty()) return false;
    const std::string caption = game::speakable(game::raw_text(kids[1]));
    if (caption.empty()) return false;
    rows_.add(b, rows_.item_of(kids[0]), caption);
    b.note_reference(box);
    return true;
  }

  // A chosen travel option: its picture's button, its name and cost, and a button with no words that removes it. Two
  // rows: the option ("Make Haste, No Cost"; Enter the picture's button, which opens the options again; Space the
  // option's tooltip), then the remove button by its tooltip.
  bool chosen(core::GraphBuilder& b, Widget box) {
    std::vector<Widget> buttons;
    core::MessageBuilder m;
    bool words = false;
    for (Widget k : game::shown_children(box)) {
      if (game::is_button(k)) { buttons.push_back(k); continue; }
      if (!game::is_text(k)) return false;
      if (const std::string s = game::speakable(game::raw_text(k)); !s.empty()) {
        m.list_item().fragment(s);
        words = true;
      }
    }
    if (!words || buttons.size() != 2) return false;
    RowExtras extras;
    extras.tooltip_from = rows_.tooltip_holder(box, 40);
    rows_.add(b, rows_.item_of(buttons[0]), m.build(), extras);
    const Widget holder = rows_.tooltip_holder(buttons[1], 8);
    const std::string remove =
        holder ? rows_.nodes().tip_line(game::path(rows_.surface().widget, holder), holder, rows_.frame()) : "";
    if (!remove.empty()) rows_.add(b, rows_.item_of(buttons[1]), remove);
    else rows_.add_part(b, buttons[1]);
    b.note_reference(box);
    return true;
  }

  WindowRows rows_;
  TreeReader reader_;
};

}  // namespace

void register_travel_planner(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<TravelPlannerScreen>());
}

}  // namespace ck3::app
