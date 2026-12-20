// The army window (`middle/army_window`, opened by selecting an army): the window's own rows as the fallback reads
// them, then the map as a Tab-stop of its own (the user, 2026-11-21: "the map view just becomes a tab step on the
// army window"; closing the window deselects the army, so the hub's Map stop never sees one). The window opens on the
// map, at the army's barony, where "March here" orders it (app/map_view.h). Escape closes the window, as the game
// does, and with it the selection.
#include "app/item_nodes.h"
#include "app/map_view.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/loc.h"

namespace ck3::app {
namespace {

class ArmyWindowScreen : public ModelledScreen {
 public:
  ArmyWindowScreen() : ModelledScreen("army_window", "middle", "army_window") { known_by({"CArmyWindow"}); }
  std::vector<core::ScreenAction> actions() override {
    std::vector<core::ScreenAction> out = ModelledScreen::actions();
    for (core::ScreenAction& a : map_.actions(core::Key("map"))) out.push_back(std::move(a));
    return out;
  }
  std::vector<core::InputCategory> input_categories() const override {
    return {core::InputCategory::UI, core::InputCategory::Map};
  }
  core::Key initial_focus_stop() const override { return core::Key("map"); }
  void on_update() override { map_.update(core::Key("map")); }
  // the next army window opens at its own army's barony
  void on_pop() override {
    ModelledScreen::on_pop();
    map_.reset();
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    b.begin_stop("rows");
    // the window down its tree (app/tree_reader.h): the header first, as the levy and regiment windows do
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
  WindowRows rows_{*this, "army/"};
  TreeReader reader_{rows_, "army/"};
  MapView map_{*this, false, "army"};
};

}  // namespace

void register_army_window(core::ScreenManager& screens) { screens.register_screen(std::make_unique<ArmyWindowScreen>()); }

}  // namespace ck3::app
