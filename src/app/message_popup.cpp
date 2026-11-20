// The game's message pop-up (`window_message_popup` in the middle layer: a message whose type, or the player's
// Message Settings, says "popup"; game/gui/window_message_popup.gui). A real window that stays until closed, read
// as: the description, the date, who or what it is about (Enter opens one), then Confirm (the next queued message,
// or close), Message Settings and Close. Its title is the screen's name. docs/game-facts.md, "Message popups".
#include "app/hud_rows.h"
#include "app/modelled_screen.h"
#include "app/screens.h"

namespace ck3::app {
namespace {

using game::Widget;

class MessagePopupScreen : public ModelledScreen {
 public:
  MessagePopupScreen() : ModelledScreen("message_popup", "middle", "window_message_popup") {}

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget confirm = need(surface.widget, "apply_button");
    if (!confirm) return;
    // The title is the screen's name; each message is a new set of rows (Confirm shows the next one in place).
    const Widget title = game::find(surface.widget, "header_text");
    const std::string prefix = "message_popup/" + (title ? game::label_of(title) : std::string()) + "/";
    std::vector<game::Item> about, buttons;
    b.begin_stop("message");
    for (const char* part : {"text", "date"}) {
      const Widget w = game::find(surface.widget, part);
      const std::string said = w && game::is_text(w) ? game::speakable(game::raw_text(w)) : std::string();
      if (!said.empty()) b.add_label(core::ControlId::structural(core::Key(prefix + part)), [said] { return said; });
    }
    for (const game::Item& item : game::items(surface.widget)) {
      if (!item.button) continue;
      const std::string c = game::class_name(item.widget);
      if (c == "CGuiPortraitButton" || (c == "CPdxGuiButtonGroup" && game::find(item.widget, "coa_overlay"))) about.push_back(item);
      else if (game::name(item.widget) != "button_close" && item.widget != confirm) buttons.push_back(item);
    }
    for (const game::Item& item : about) {
      const std::string label = nodes_.label(item, current_frame());
      if (!label.empty()) b.add_item(ItemNodes::id(item, prefix), nodes_.node(surface, item, label));
    }
    add(b, surface, game::describe(confirm, game::path(surface.widget, confirm)), prefix, {});
    for (const game::Item& item : buttons)   // Message Settings, by its window's name
      add(b, surface, item, prefix, hud_rows::engine("MESSAGE_SETTINGS_WINDOW_NAME"));
    if (const Widget close = game::find(surface.widget, "button_close"))
      add(b, surface, game::describe(close, game::path(surface.widget, close)), prefix, {});
  }

 private:
  void add(core::GraphBuilder& b, const game::Surface& s, const game::Item& item, const std::string& prefix,
           std::string label) {
    if (label.empty()) label = nodes_.label(item, current_frame());
    if (!label.empty()) b.add_item(ItemNodes::id(item, prefix), nodes_.node(s, item, label));
  }
  ItemNodes nodes_{*this};
};

}  // namespace

void register_message_popup(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<MessagePopupScreen>());
}

}  // namespace ck3::app
