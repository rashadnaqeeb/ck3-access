// The game's toasts as a pop-up of the mod's (the user, 2026-11-20): a toast that arrives opens at once over
// everything, the game told to hold it (its own hover hold, so it does not hide itself after 11 seconds), and it
// stays until the player dismisses it, which is the game's own dismiss: the next queued toast then comes into the
// same pop-up. Rows: the title, the description, what it is about (portraits and coats of arms: Enter opens one),
// Message Settings, Dismiss. Escape dismisses. docs/game-facts.md, "Toasts".
#include "app/hud_rows.h"
#include "app/mod_screen.h"
#include "app/screens.h"
#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/loc.h"
#include "game/hud.h"
#include "game/toasts.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

game::Surface toast_surface() { return hud_rows::part("toasts", "toast_container_widget"); }

std::string text_of(Widget under, std::string_view name) {
  const Widget w = under ? game::find(under, name) : nullptr;
  return w && game::is_text(w) ? game::speakable(game::raw_text(w)) : std::string();
}

class ToastScreen : public core::Screen {
 public:
  std::string_view key() const override { return "mod.toast"; }
  // Over the mod's own screens too: a toast is news, and the player decided it comes at once.
  int layer() const override { return ModScreen::kLayer * 2; }
  bool wrap() const override { return true; }
  std::string screen_name() const override { return loc::text("toast.name"); }
  bool is_active() override {
    if (!game::hud::in_game() || game::toasts::count() <= 0) return false;
    const game::Surface s = toast_surface();
    return game::is_widget(s.widget) && !text_of(s.widget, "title").empty();
  }
  void on_push() override { game::toasts::hold(); }
  // Every frame while it shows: a toast that came into the pop-up after the last one was dismissed is held too.
  void on_update() override { game::toasts::hold(); }
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [] { game::toasts::dismiss(); }}};
  }

  void build(core::GraphBuilder& b) override {
    const game::Surface s = toast_surface();
    if (!game::is_widget(s.widget)) return;
    const Widget content = game::find(s.widget, "toast_content");
    if (!content) return;
    const std::string title = text_of(content, "title"), desc = text_of(content, "desc");
    // Every row's identity carries the title: the next toast is a new pop-up's worth of rows, read from its title.
    const std::string prefix = "toast/" + title + "/";
    b.begin_stop("toast");
    b.add_label(core::ControlId::structural(core::Key(prefix + "title")), [title] { return title; });
    if (!desc.empty()) b.add_label(core::ControlId::structural(core::Key(prefix + "desc")), [desc] { return desc; });
    // What it is about, and its first button, Message Settings (its second is the dismiss, the pop-up's own last row).
    bool settings_seen = false;
    for (const game::Item& item : game::items(content)) {
      if (!item.button) continue;
      const std::string c = game::class_name(item.widget);
      const bool about = c == "CGuiPortraitButton" || (c == "CPdxGuiButtonGroup" && game::find(item.widget, "coa_overlay"));
      const bool action = game::is_under(item.widget, game::find(content, "button_dismiss_all_toasts"));
      if (!about && !action) continue;
      if (action && settings_seen) continue;
      if (action) settings_seen = true;
      // Message Settings says "Click to open Message Settings": its window's own name instead.
      std::string label = action ? hud_rows::engine("MESSAGE_SETTINGS_WINDOW_NAME") : nodes_.label(item, current_frame());
      if (label.empty()) continue;
      game::Item it = item;
      it.key = game::path(s.widget, item.widget);
      b.add_item(ItemNodes::id(it, prefix), nodes_.node(s, it, label));
    }
    b.add_item(core::ControlId::structural(core::Key(prefix + "dismiss")),
               controls::button([] { return loc::text("toast.dismiss"); }, [] { game::toasts::dismiss(); }));
  }

 private:
  ItemNodes nodes_{*this};
};

}  // namespace

void register_toast(core::ScreenManager& screens) { screens.register_screen(std::make_unique<ToastScreen>()); }

}  // namespace ck3::app
