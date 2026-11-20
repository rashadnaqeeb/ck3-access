// The in-game menu, opened with Escape in a game (`ingame_pausemenu` in the `frontend` layer;
// game/gui/frontend_ingame_menu.gui).
//
// From the picture: the game's banner; Resume; Save Game, Load Game, Open for Multiplayer, Switch Character, Exit
// Game; a row of four small captioned pictures (Account, Settings, Achievements, Game Rules), the last with two small
// marks beside it that say whether this is an Ironman game and whether achievements can be earned; the version line.
// In a game with other players a box above the buttons says whether the game is paused, how many play, and offers
// the lobby; in an Ironman game a line explains why there is no Save.
//
// Stops: the menu (Resume to Exit Game, with the multiplayer box and the Ironman line where they show), the four
// small buttons, the version line. Game Rules reads the two marks after its name. Escape is Resume's own shortcut.
// The window has no title: it is named with the game's word "Menu".
#include <memory>

#include "app/screens.h"
#include "app/modelled_screen.h"
#include "core/graph_builder.h"
#include "core/loc.h"

namespace ck3::app {
namespace {

using game::Widget;

constexpr const char* kLayer = "frontend";
constexpr const char* kSurface = "ingame_pausemenu";

bool ends_with(const std::string& s, std::string_view end) {
  return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

class PauseMenuScreen : public ModelledScreen {
 public:
  PauseMenuScreen() : ModelledScreen("pause_menu", kLayer, kSurface) {}
  std::string screen_name() const override { return game::speakable(game::localize("MENU")); }
  core::Key initial_focus_stop() const override { return core::Key("menu"); }
  // Save, Load, Settings and the rest open over the menu, which stays: come back to where the player was.
  bool keep_state_on_pop() const override { return true; }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    surface_ = surface;
    const Widget root = surface.widget;
    if (!need(root, "resume_button")) return;
    const Widget small_row = parent_of(root, "settings");   // Account, Settings, Achievements, Game Rules
    std::vector<game::Item> menu, more, version;
    for (game::Item& item : game::items(root)) {
      if (ends_with(item.key, "/copy_build_version")) version.push_back(std::move(item));
      else if (small_row && game::is_under(item.widget, small_row)) more.push_back(std::move(item));
      else menu.push_back(std::move(item));
    }
    const int frame = current_frame();
    b.begin_stop("menu");
    for (std::size_t i = 0; i < menu.size(); i++) add(b, menu, i, frame);
    b.begin_stop("more");
    for (std::size_t i = 0; i < more.size(); i++) add(b, more, i, frame);
    b.begin_stop("version");
    for (std::size_t i = 0; i < version.size(); i++) add(b, version, i, frame);
  }

 private:
  static Widget parent_of(Widget root, std::string_view name) {
    const Widget w = game::find(root, name);
    return w ? game::parent(w) : nullptr;
  }

  void add(core::GraphBuilder& b, const std::vector<game::Item>& items, std::size_t i, int frame) {
    const game::Item& item = items[i];
    const std::string label = nodes_.label(items, i, frame);
    if (label.empty()) return;
    RowExtras extras;
    if (game::name(item.widget) == "game_rules") extras.description = game_marks(item, frame);
    core::NodeVtablePtr vt = nodes_.node(surface_, item, label, extras);
    // While Save, Load or Settings is open over the menu the game greys most of its buttons (the .gui file's
    // `pause_submenu`); Settings is greyed for no other reason. That is not news: the button under focus would
    // otherwise say "disabled" as the window opens over it.
    const Widget settings = game::find(surface_.widget, "settings");
    const Widget w = item.widget;
    for (core::NodeAnnouncement& part : vt->announcements)
      if (part.kind == core::announcement_kinds::kEnabled)
        part.text = [w, settings] {
          const bool greyed = game::is_widget(w) && game::disabled(w);
          const bool submenu = settings && game::is_widget(settings) && game::disabled(settings);
          return greyed && !submenu ? loc::text("state.disabled") : std::string();
        };
    b.add_item(ItemNodes::id(item, "pause_menu:"), vt);
  }

  // The two marks beside Game Rules (pictures the game shows one of each pair of): "Ironman Disabled" or "Ironman
  // Enabled", and "Achievements Available" or "Achievements Not Available!". Each says it in its tooltip.
  std::string game_marks(const game::Item& rules, int frame) {
    const Widget holder = game::parent(rules.widget);
    if (!holder) return {};
    std::string out;
    int index = 0;
    auto tip = [&](Widget w) { return nodes_.tip_line("pause_menu:mark" + std::to_string(index++), w, frame); };
    for (Widget part : game::shown_children(holder)) {
      if (part == rules.widget) continue;
      for (Widget mark : game::shown_children(part)) {
        // The Ironman mark is a holder around the picture; either may carry the tooltip.
        std::string said = tip(mark);
        const std::vector<Widget> inner = game::shown_children(mark);
        if (said.empty() && inner.size() == 1) said = tip(inner[0]);
        if (!said.empty()) out += (out.empty() ? "" : loc::current().punctuation().list) + said;
      }
    }
    return out;
  }

  ItemNodes nodes_{*this};
  game::Surface surface_;
};

}  // namespace

void register_pause_menu(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<PauseMenuScreen>());
}

}  // namespace ck3::app
