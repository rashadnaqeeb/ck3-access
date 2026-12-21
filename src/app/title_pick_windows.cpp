// The windows whose map picks something: Grant Titles (`middle/grant_titles_interaction_window`) and Revoke
// Title (`middle/revoke_titles_interaction_window`), which pick titles, and the activity planner
// (`middle/activity_planner`, a feast's or a pilgrimage's planning), whose second page picks a place. Each is the window's own rows as the fallback reads them (its
// list of titles, the domain size, the government, the effects, Send), then the map as a Tab-stop of its own, as the
// army window has it (docs/design-notes.md, "Mode one": a pick opens the view, the pick's row at a county and its
// baronies). The window opens on its rows: its list is already the titles that can be picked. Escape closes it, as
// the game does. The planner has the map only while it picks a place (game::map::activity_pick), and focus goes
// there when it begins: its page says only "The locations you can pick from are displayed on the map".
#include "app/app.h"
#include "app/item_nodes.h"
#include "app/map_view.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/travel_options.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/loc.h"
#include "game/map.h"

namespace ck3::app {
namespace {

class TitlePickScreen : public ModelledScreen {
 public:
  // `placing`: the map only while the activity planner picks a place
  TitlePickScreen(const char* key, const char* surface, const char* view, bool placing = false)
      : ModelledScreen(key, "middle", surface), placing_(placing) {
    known_by({view});
    // the planner's options page holds the travel planner's own part: its travel options read as there
    if (placing_)
      reader_.read_own = [this](core::GraphBuilder& b, game::Widget box) {
        return travel_options::slot(rows_, b, box) || travel_options::chosen(rows_, b, box);
      };
  }
  std::vector<core::ScreenAction> actions() override {
    std::vector<core::ScreenAction> out = ModelledScreen::actions();
    for (core::ScreenAction& a : map_.actions(core::Key("map"))) out.push_back(std::move(a));
    return out;
  }
  std::vector<core::InputCategory> input_categories() const override {
    return {core::InputCategory::UI, core::InputCategory::Map};
  }
  void on_update() override { map_.update(core::Key("map")); }
  void on_pop() override {
    ModelledScreen::on_pop();
    map_.reset();
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    b.begin_stop("rows");
    // the window down its tree (app/tree_reader.h): the header first, as the army window does
    rows_.begin(surface, current_frame());
    reader_.begin();
    if (const game::Widget header = Parts::optional(surface.widget, "header")) {   // a window may have none
      rows_.add_part(b, header);
      b.note_reference(header);
    }
    // the planner's kinds (a Pious or a Worldly Pilgrimage): the chosen one is marked only by a glow whose `visible`
    // is this condition
    for (const game::Widget k : game::every_where(surface.widget, [](game::Widget w) {
           return game::is_button(w) && game::name(w) == "special_option_button";
         }))
      rows_.selected_when(k, "[ObjectsEqual( ActiveActivityOption.GetOption, ActivityOption.Self )]");
    reader_.read(b, surface.widget);
    reader_.finish(b);
    rows_.add_part(b, surface.widget);   // what the reading did not take
    const bool picking = !placing_ || game::map::activity_pick();
    const bool begun = placing_ && picking && !was_picking_;
    const bool ended = placing_ && !picking && was_picking_;
    was_picking_ = picking;
    // a place picked: once the planner's options page shows (its `bottom_right_area`, shown in the options stage),
    // focus to its top, not to whatever row took the place of the map's (Quit Activity Planning)
    if (ended) to_top_ = true;
    if (picking) to_top_ = false;
    // The options page comes while the place's page fades out (`location_selection_guide`) and, the first time
    // after a load, while the place's option editor is still open (`editing_option`, `IsEditingOption`, its Close
    // first in the stop); the rows' places in the tree move as they go. Focus goes to the top once both are
    // hidden, the options page (its `bottom_right_area`) shown, and the game has run a frame since.
    if (to_top_ && current_screen() == this) {
      const auto gone = [&](const char* name) {   // the planner's own parts
        const game::Widget w = Parts::optional(surface.widget, name);
        return !w || game::hidden(w);
      };
      const bool settled = !gone("bottom_right_area") && gone("location_selection_guide") && gone("editing_option");
      if (!settled) settled_at_ = -1;
      else if (settled_at_ < 0) settled_at_ = game::frame_counter();
      else if (game::frame_passed_since(settled_at_)) {
        if (const std::optional<core::ControlId> top = b.first_in_stop(core::Key("rows"))) focus_row(*top);
        to_top_ = false;
        settled_at_ = -1;
      }
    }
    // until then the picked row stays where it was, saying it is loading: focus waits on it, and no row of the page
    // being taken down is read on the way
    if (to_top_) {
      b.begin_stop("map");
      b.add_label(core::ControlId::structural(core::Key(std::string(key()) + "/map/place")),
                  [] { return loc::text("screen.loading"); });
    }
    if (!picking) return;
    b.begin_stop("map").push_context(loc::text("section.map"));
    map_.build(b, std::string(key()) + "/map/", surface.widget);
    b.pop_context();
    // the page that picks a place has come: focus to where you stand on the map (its own row says only that the
    // places are on the map)
    if (begun && current_screen() == this) map_.focus_here();
  }

 private:
  WindowRows rows_{*this, std::string(key()) + "/"};
  TreeReader reader_{rows_, std::string(key()) + "/"};
  MapView map_{*this, false, std::string(key())};
  bool placing_ = false;
  bool was_picking_ = false;
  bool to_top_ = false;   // a place was picked: focus to the top when the next page shows
  int settled_at_ = -1;   // the game's frame when that page was first seen shown and the place's gone
};

}  // namespace

void register_title_picks(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<TitlePickScreen>("grant_titles", "grant_titles_interaction_window",
                                                                   "CGrantTitlesInteractionWindow"));
  screens.register_screen(std::make_unique<TitlePickScreen>("revoke_title", "revoke_titles_interaction_window",
                                                                   "CRevokeTitleInteractionWindow"));
  screens.register_screen(
      std::make_unique<TitlePickScreen>("activity_planner", "activity_planner", "CActivityPlanner", true));
}

}  // namespace ck3::app
