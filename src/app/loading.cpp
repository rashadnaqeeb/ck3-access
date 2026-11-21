// The game loading, two ways.
//
// The loading screen (`load_screen` in the base layer; game/gui/frontend_loadingscreen_savegame.gui), shown while a
// new game is generated and while a save loads: a picture, a turning emblem with the progress beside it at the top
// left ("Generating world from history: 37%", then "Loading: 33%"), and at the bottom left a box with a tip, which
// is a game concept with its explanation or a quote. The screen is "Loading" and focus lands on the tip, so the two
// are read at once, in that order; the progress is the row above it, read as it stands when focus comes to it. The
// progress is never read by itself as it changes: it moves several times a second.
//
// The game building its front end: at start-up its first loading screen ("Initializing Game...",
// game/gui/preload/frontend_loadingscreen.gui) is drawn before the game has the interface the mod reads (no GUI
// context for the first ten seconds or so, seen live 2026-11-19), so it cannot be read; then, and again on leaving a
// game, the front end shows all its views at once for a while. Meanwhile (app/surface_screen.h,
// front_end_building) the building screen says "Loading" in the game's stead and holds nothing else; Up or Down
// says it again (the user, 2026-11-19: in the VM the start takes four minutes, and silence says nothing about
// whether it is still going).
#include <memory>

#include "app/screens.h"
#include "app/modelled_screen.h"
#include "app/speech.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

constexpr const char* kLayer = "_layer_";
constexpr const char* kSurface = "load_screen";

std::string live_text(Widget w) {
  return game::is_widget(w) && game::is_text(w) ? game::speakable(game::raw_text(w)) : std::string();
}

class LoadingScreen : public ModelledScreen {
 public:
  LoadingScreen() : ModelledScreen("loading", kLayer, kSurface, 1) {}
  std::string screen_name() const override { return loc::text("screen.loading"); }
  // Nothing to leave by: Escape does nothing here, in the game as in the mod.
  std::vector<core::ScreenAction> actions() override { return {}; }

 protected:
  // The tip box is filled a frame after the screen shows, or so it may be: wait for it, so focus starts on it. A
  // screen with no tip box (an interface mod's) is read as it is.
  bool ready(const game::Surface& surface) override {
    const Widget tip = game::find(surface.widget, "load_tip_text");   // lint: any (whether to wait; model() finds it)
    return !tip || !live_text(tip).empty();
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget root = surface.widget;
    const Widget status = need(root, "load_status_text");
    const Widget tip = part(root, "load_tip_text");
    b.begin_stop("loading");
    if (status)
      b.add_item(core::ControlId::referenced(status, core::Key("loading:status")),
                 controls::text([status] { return live_text(status); }));
    if (tip && !live_text(tip).empty()) {
      // A tip names game concepts: Space opens it in the tooltip reader, where they can be followed.
      game::Item item = game::describe(tip, game::path(root, tip));
      const core::ControlId id = ItemNodes::id(item, "loading:");
      b.add_item(id, nodes_.node(surface, item, item.label));
      b.set_start(id);
    }
  }

 private:
  ItemNodes nodes_{*this};
};

// While the game builds its front end: "Loading", and nothing to move to. There is nothing yet to give a key to, so
// the keys are the mod's: Up and Down say "Loading" again, and nothing else does anything.
class BuildingScreen : public core::Screen {
 public:
  std::string_view key() const override { return "building"; }
  bool is_active() override { return front_end_building(); }
  int layer() const override { return 1; }
  std::string screen_name() const override { return loc::text("screen.loading"); }
  bool captures_raw_input() const override { return true; }
  bool allows_typeahead() const override { return false; }
  void on_update() override {
    const core::KeySource& k = game::keys::source();
    if (k.just_pressed(game::keys::Up) || k.just_pressed(game::keys::Down)) speech::speak(screen_name(), true);
  }
};

}  // namespace

void register_loading(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<LoadingScreen>());
  screens.register_screen(std::make_unique<BuildingScreen>());
}

}  // namespace ck3::app
