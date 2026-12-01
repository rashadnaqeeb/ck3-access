// The game's toasts as a pop-up of the mod's (the user, 2026-11-20): a toast that arrives opens at once over
// everything, the game told to hold it (its own hover hold, so it does not hide itself after 11 seconds), and it
// stays until the player dismisses it, which is the game's own dismiss: the next queued toast then comes into the
// same pop-up. Rows: the title, the description, what it is about (portraits and coats of arms: Enter opens one),
// Message Settings, Dismiss. Escape dismisses. docs/game-facts.md, "Toasts".
#include "app/app.h"
#include "app/hud_rows.h"
#include "app/mod_screen.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/loc.h"
#include "game/hud.h"
#include "game/toasts.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

// By the toasts' own view (game/views.h) where the game can say, else by its name.
game::Surface toast_surface() { return ModelledScreen::surface_of("CToastMessageHandler", "toasts", "toast_container_widget"); }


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
    if (!game::is_widget(s.widget)) return false;
    // up once its title is filled in; up at once when the pop-up has no title at all, to say a part is gone
    return !game::text_named(s.widget, "title").empty() || !game::find_any(s.widget, "title");   // lint: any (model() finds it)
  }
  void on_push() override { game::toasts::hold(); }
  // Every frame while it shows: a toast that came into the pop-up after the last one was dismissed is held too.
  void on_update() override { game::toasts::hold(); }
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [this] { dismiss(); }}};
  }

  // Through build_checked (modelled_screen.h): a part of the pop-up gone is said in a first row.
  void build(core::GraphBuilder& b) override { build_checked(b, parts_, key(), [this, &b] { model(b); }); }

 private:
  void model(core::GraphBuilder& b) {
    game::Surface s = toast_surface();
    if (!game::is_widget(s.widget)) s = hud_rows::part("toasts", "toast_container_widget", parts_);   // says what is gone
    if (!game::is_widget(s.widget)) return;
    const Widget content = parts_.find(s.widget, "toast_content");
    if (!content) return;
    const std::string title = parts_.text(content, "title"), desc = parts_.text(content, "desc");
    // After a dismiss the next toast comes into the same pop-up, its texts filled in by the game's next frame: once
    // that frame has run, the rows are a new toast's (their identities carry a count of dismisses, so two toasts
    // alike are two), and focus goes to its title, read as the pop-up's first line (the user, 2026-11-20).
    bool land = false;
    if (dismissed_ && game::frame_passed_since(dismissed_at_)) {
      dismissed_ = false;
      ++shown_;
      land = true;
    }
    const std::string prefix = "toast/" + std::to_string(shown_) + "/";
    b.begin_stop("toast");
    // The title, and a description without links: Enter dismisses (the user: "pressing enter on any part of this
    // that isn't a link ... dismisses"). A description with links opens them, as Space does.
    const core::ControlId title_id = core::ControlId::structural(core::Key(prefix + "title"));
    auto title_vt = controls::text([title] { return title; });
    title_vt->on_activate = [this] { dismiss(); };
    b.add_item(title_id, title_vt);
    if (!desc.empty()) {
      const Widget d = parts_.find(content, "desc");
      const bool links = d && has_links(game::raw_text(d));
      core::Screen* screen = this;
      auto desc_vt = controls::text([desc] { return desc; }, [screen, d] { if (game::is_widget(d)) ItemNodes::open_tooltip(*screen, d, d); });
      if (links) desc_vt->on_activate = [screen, d] { if (game::is_widget(d)) ItemNodes::open_tooltip(*screen, d, d); };
      else desc_vt->on_activate = [this] { dismiss(); };
      b.add_item(core::ControlId::structural(core::Key(prefix + "desc")), desc_vt);
    }
    // What it is about, and its first button, Message Settings (its second is the dismiss, the pop-up's own last row).
    bool settings_seen = false;
    const Widget actions = parts_.find(content, "button_dismiss_all_toasts");
    for (const game::Item& item : game::items(content)) {
      if (!item.button) continue;
      const bool about = game::is_portrait_or_coat(item.widget);
      const bool action = game::is_under(item.widget, actions);
      if (!about && !action) continue;
      if (action && settings_seen) continue;
      if (action) settings_seen = true;
      game::Item it = item;
      it.key = game::path(s.widget, item.widget);
      // Message Settings says "Click to open Message Settings": its window's own name instead. A portrait whose
      // tooltip starts with an opinion ("+83") is named by the line after it, the opinion read after the name.
      std::string label = action ? hud_rows::engine("MESSAGE_SETTINGS_WINDOW_NAME") : nodes_.label(item, current_frame());
      RowExtras extras;
      if (game::is_portrait(item.widget) && core::is_opinion(label)) {
        const std::string opinion = label;
        label.clear();
        for (const std::string& line : nodes_.tip_lines(it.key, item.widget, current_frame()))
          if (!core::is_opinion(line)) { label = line; break; }
        extras.description = opinion;
        extras.named_from = opinion;   // the tooltip's opinion line is said already; its name line is the label
      }
      if (label.empty()) continue;
      b.add_item(ItemNodes::id(it, prefix), nodes_.node(s, it, label, extras));
    }
    b.add_item(core::ControlId::structural(core::Key(prefix + "dismiss")),
               controls::button([] { return loc::text("toast.dismiss"); }, [this] { dismiss(); }));
    if (land) focus_row(title_id);   // a pending request: applied to this render
  }

  void dismiss() {
    dismissed_ = true;
    dismissed_at_ = game::frame_counter();
    game::toasts::dismiss();
  }
  static bool has_links(const std::string& raw) {
    for (const core::TextLine& line : core::clean_game_text(raw).lines)
      if (!line.links.empty()) return true;
    return false;
  }

  ItemNodes nodes_{*this};
  bool dismissed_ = false;   // dismissed, and the game has not drawn the next toast yet
  int dismissed_at_ = 0;
  int shown_ = 0;            // toasts shown by this pop-up: part of every row's identity
  Parts parts_;
};

}  // namespace

void register_toast(core::ScreenManager& screens) {
  claim_view("CToastMessageHandler");   // the pop-up reads it; the fallback leaves it, whatever its name
  screens.register_screen(std::make_unique<ToastScreen>());
}

}  // namespace ck3::app
