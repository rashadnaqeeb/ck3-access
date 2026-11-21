// The DLC List (`dlc_list_overlay`, the .gui files' `widget_dlc_list_with_overlay`): opened by "Show Full DLC List"
// on the New Game screen (and from the multiplayer lobby), drawn over the screen it was opened from, which is dimmed.
// Modelled from the picture of it: a title, a scrolling list of entries (a small picture, the DLC's name, "Enabled"
// or "Not enabled", a Visit Store button, and under them what the DLC is), and Close.
//
// One row per DLC: its name and whether it is enabled, then, read after the row, what it is and what Enter does
// (the button's own caption, "Visit Store"). Then Close. Escape presses the window's own close button: the screen
// underneath has a shortcut on Escape too, and the mod does not leave it to chance which of them the game picks.
#include <memory>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/loc.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

constexpr const char* kLayer = "_layer_";
constexpr const char* kHosts[] = {"frontend_bookmarks"};   // the screens that carry the overlay (the lobby: not seen yet)
constexpr const char* kOverlay = "dlc_list_overlay";

Widget overlay_now() {
  for (const char* host : kHosts) {
    const game::Surface s = showing(kLayer, host);
    if (!game::is_widget(s.widget)) continue;
    if (const Widget w = game::find(s.widget, kOverlay)) return w;   // lint: any (whether it is up; New Game expects it)
  }
  return nullptr;
}

class DlcListScreen : public core::Screen {
 public:
  std::string_view key() const override { return "dlc_list"; }
  bool is_active() override { return overlay_now() != nullptr; }
  int layer() const override { return 2; }   // over the screen it was opened from
  bool wrap() const override { return true; }
  std::string screen_name() const override {
    const Widget overlay = overlay_now();
    const Widget title = overlay ? game::find(overlay, "header_text") : nullptr;   // lint: any (a name only)
    return title ? game::label_of(title) : std::string();
  }
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [] {
               const Widget overlay = overlay_now();
               const Widget close = overlay ? game::find(overlay, "button_close") : nullptr;   // lint: any (on Escape; model() expects it)
               if (close && game::is_button(close) && !game::disabled(close)) game::click(close);
             }}};
  }

  // Through build_checked (modelled_screen.h): a part of the overlay gone is said in a first row.
  void build(core::GraphBuilder& b) override { build_checked(b, parts_, key(), [this, &b] { model(b); }); }

 private:
  Parts parts_;

  void model(core::GraphBuilder& b) {
    const Widget overlay = overlay_now();
    if (!overlay) return;
    parts_.expect(overlay, "button_close");   // what Escape presses
    const Widget list = game::first_where(overlay, [](Widget w) { return game::is_scroll_area(w); });
    const Widget header = parts_.find(overlay, "header");
    const loc::Punctuation& p = loc::current().punctuation();
    if (list) {
      b.begin_stop("list");
      int index = 0;
      for (const game::Item& item : game::items(list)) {
        if (item.kind != game::Kind::Button) continue;
        // An entry: a row holding the name, the state and the store button; under the row, what the DLC is.
        const Widget button = item.widget;
        const Widget row = game::parent(button);
        const Widget entry = row ? game::parent(row) : nullptr;
        if (!entry) continue;
        std::vector<std::string> head;
        for (Widget k : game::shown_children(row))
          if (game::is_text(k)) head.push_back(game::speakable(game::raw_text(k)));
        std::string label;
        for (const std::string& t : head)
          if (!t.empty()) label += (label.empty() ? "" : p.list) + t;
        if (label.empty()) continue;
        std::string about;
        for (Widget k : game::shown_children(entry))
          if (game::is_text(k)) about = game::speakable(game::raw_text(k));
        if (!item.label.empty()) about += (about.empty() ? "" : game::ends_sentence(about) ? p.words : p.sentence) + item.label;
        auto vt = controls::button(
            [label] { return label; },
            [button] { if (game::is_widget(button) && game::is_button(button) && !game::disabled(button)) game::click(button); },
            [button] { return !(game::is_widget(button) && game::disabled(button)); });
        vt->announcements.push_back(controls::tooltip_part([about] { return about; }));
        b.add_item(core::ControlId::referenced(button, core::Key("dlc:" + std::to_string(index++))), vt);
      }
    }
    // What is left: Close. (The header's X is Escape; the button behind the window that fills the screen is a
    // click outside it, which also closes.)
    for (const game::Item& item : game::items(overlay)) {
      if (item.kind != game::Kind::Button || item.label.empty()) continue;
      if ((list && game::is_under(item.widget, list)) || (header && game::is_under(item.widget, header))) continue;
      const Widget button = item.widget;
      const std::string label = item.label;
      b.begin_stop(core::Key("control:" + item.key));
      b.add_item(core::ControlId::referenced(button, core::Key("dlc:control:" + item.key)),
                 controls::button([label] { return label; }, [button] {
                   if (game::is_widget(button) && game::is_button(button) && !game::disabled(button)) game::click(button);
                 }));
    }
  }
};

}  // namespace

void register_dlc_list(core::ScreenManager& screens) { screens.register_screen(std::make_unique<DlcListScreen>()); }

}  // namespace ck3::app
