// The game's small dialogs (game/gui/shared/dialogs.gui, all built on `base_dialog` in the `confirmation` layer):
// a title, a message, sometimes something to fill in, and one or two buttons. "Are you sure you want to delete the
// preset?", "The game needs a restart", "Rename".
//
// After wotr-access's MessageModalScreen: the title is the screen's name, focus lands on the message so it is read
// at once and can be read again (and its linked words followed), and each control after it is a stop of its own,
// in the game's order. Escape is the game's own shortcut for the dialog's Cancel.
#include <memory>

#include "app/screens.h"
#include "app/surface_screen.h"
#include "core/graph_builder.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

constexpr const char* kLayer = "confirmation";
// Every window dialogs.gui makes from `base_dialog`.
constexpr const char* kDialogs[] = {"basic_info_popup", "basic_confirmation_popup", "basic_image_info_popup", "rename_popup"};

class DialogScreen : public core::Screen {
 public:
  explicit DialogScreen(std::string surface) : surface_name_(std::move(surface)), key_("dialog:" + surface_name_) {}
  std::string_view key() const override { return key_; }
  bool is_active() override {
    const game::Surface s = showing(kLayer, surface_name_);
    if (!s.widget) return false;
    order_ = 1000 + s.order;
    return true;
  }
  int layer() const override { return order_; }
  bool wrap() const override { return true; }
  std::string screen_name() const override {
    const game::Surface s = showing(kLayer, surface_name_);
    if (!game::is_widget(s.widget)) return {};
    const game::Widget title = game::find(s.widget, "header_text");
    return title ? game::label_of(title) : std::string();
  }
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [] { game::keys::pass_to_game(game::keys::Escape); }}};
  }

  void build(core::GraphBuilder& b) override {
    surface_ = showing(kLayer, surface_name_);
    if (!game::is_widget(surface_.widget)) return;
    const std::vector<game::Item> items = game::items(surface_.widget);
    bool in_message = false;
    for (std::size_t i = 0; i < items.size(); i++) {
      const game::Item& item = items[i];
      if (item.key.find("/header/") != std::string::npos) continue;   // the title: the screen's name
      // The button behind the dialog that fills the screen (a click outside means Cancel): Escape does that.
      if (item.kind == game::Kind::Button && item.label.empty() && item.key.rfind('/') == 0) continue;
      if (item.kind == game::Kind::Text) {
        // A text right before a field or a list is that control's name; any other is the message.
        if (i + 1 < items.size() && names_next(items[i + 1])) continue;
        if (!in_message) b.begin_stop("message");
        in_message = true;
        b.add_item(ItemNodes::id(item, "dialog:"), nodes_.node(surface_, item, item.label));
        continue;
      }
      in_message = false;
      std::string label = nodes_.label(item, current_frame());
      if (label.empty() && i > 0 && items[i - 1].kind == game::Kind::Text && names_next(item)) label = items[i - 1].label;
      b.begin_stop(core::Key("control:" + item.key));
      b.add_item(ItemNodes::id(item, "dialog:"), nodes_.node(surface_, item, label));
    }
  }

 private:
  // The kinds of control the game names with a text beside them, not on them.
  static bool names_next(const game::Item& item) {
    return item.label.empty() && (item.kind == game::Kind::Edit || item.kind == game::Kind::Dropdown ||
                                  item.kind == game::Kind::Slider);
  }

  std::string surface_name_, key_;
  ItemNodes nodes_{*this};
  game::Surface surface_;
  int order_ = 0;
};

}  // namespace

void register_dialogs(core::ScreenManager& screens) {
  for (const char* name : kDialogs) {
    claim(kLayer, name);
    screens.register_screen(std::make_unique<DialogScreen>(name));
  }
}

}  // namespace ck3::app
