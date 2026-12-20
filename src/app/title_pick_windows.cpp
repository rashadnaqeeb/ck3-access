// The two interactions whose map picks titles: Grant Titles (`middle/grant_titles_interaction_window`) and Revoke
// Title (`middle/revoke_titles_interaction_window`). Each is the window's own rows as the fallback reads them (its
// list of titles, the domain size, the government, the effects, Send), then the map as a Tab-stop of its own, as the
// army window has it (docs/design-notes.md, "Mode one": a pick opens the view, the pick's row at a county and its
// baronies). The window opens on its rows: its list is already the titles that can be picked. Escape closes it, as
// the game does.
#include "app/item_nodes.h"
#include "app/map_view.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/loc.h"

namespace ck3::app {
namespace {

class TitlePickScreen : public ModelledScreen {
 public:
  TitlePickScreen(const char* key, const char* surface, const char* view) : ModelledScreen(key, "middle", surface) {
    known_by({view});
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
    reader_.read(b, surface.widget);
    reader_.finish(b);
    rows_.add_part(b, surface.widget);   // what the reading did not take
    b.begin_stop("map").push_context(loc::text("section.map"));
    map_.build(b, std::string(key()) + "/map/", surface.widget);
    b.pop_context();
  }

 private:
  WindowRows rows_{*this, std::string(key()) + "/"};
  TreeReader reader_{rows_, std::string(key()) + "/"};
  MapView map_{*this, false, std::string(key())};
};

}  // namespace

void register_title_picks(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<TitlePickScreen>("grant_titles", "grant_titles_interaction_window",
                                                                   "CGrantTitlesInteractionWindow"));
  screens.register_screen(std::make_unique<TitlePickScreen>("revoke_title", "revoke_titles_interaction_window",
                                                                   "CRevokeTitleInteractionWindow"));
}

}  // namespace ck3::app
