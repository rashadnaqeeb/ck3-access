// The game's small dialogs (game/gui/shared/dialogs.gui, all built on `base_dialog` in the `confirmation` layer):
// a title, a message, sometimes something to fill in, and one or two buttons. "Are you sure you want to delete the
// preset?", "The game needs a restart", "Rename".
//
// Found by the game's own list of them (game/views.h, "dialogs": the pop-up handler keeps every CGameDialog the game
// makes), whatever their layer: each window of dialogs.gui by its own screen, and any other dialog (the dynasty
// perk's confirmation, a later patch's new kind, one a mod renamed) by the last, read the same way.
//
// After wotr-access's MessageModalScreen: the title is the screen's name, focus lands on the message so it is read
// at once and can be read again (and its linked words followed), and each control after it is a stop of its own,
// in the game's order. Escape is the game's own shortcut for the dialog's Cancel.
#include <memory>

#include "app/screens.h"
#include "app/modelled_screen.h"
#include "core/graph_builder.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

constexpr const char* kLayer = "confirmation";
// Every window dialogs.gui makes from `base_dialog`.
constexpr const char* kDialogs[] = {"basic_info_popup", "basic_confirmation_popup", "basic_image_info_popup", "rename_popup"};

class DialogScreen : public ModelledScreen {
 public:
  explicit DialogScreen(const std::string& surface) : ModelledScreen("dialog:" + surface, kLayer, surface), name_(surface) {
    known_by({"dialogs"});
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    surface_ = surface;
    const std::vector<game::Item> items = game::items(surface_.widget);
    bool in_message = false;
    for (std::size_t i = 0; i < items.size(); i++) {
      const game::Item& item = items[i];
      if (item.key.find("/header/") != std::string::npos) continue;   // the title: the screen's name
      // The button behind the dialog that fills the screen (a click outside means Cancel): Escape does that.
      if (item.kind == game::Kind::Button && item.label.empty() && item.key.rfind('/') == 0) continue;
      if (item.kind == game::Kind::Text) {
        // A text beside a control with no text of its own is that control's name; any other is the message.
        if (captions::is_caption(items, i)) continue;
        if (!in_message) b.begin_stop("message");
        in_message = true;
        b.add_item(ItemNodes::id(item, "dialog:"), nodes_.node(surface_, item, item.label));
        continue;
      }
      in_message = false;
      const std::string label = nodes_.label(items, i, current_frame());
      b.begin_stop(core::Key("control:" + item.key));
      b.add_item(ItemNodes::id(item, "dialog:"), nodes_.node(surface_, item, label));
    }
  }

 protected:
  bool accepts(const game::Surface& s) const override {
    if (!name_.empty()) return s.name == name_;
    for (const char* d : kDialogs)
      if (s.name == d) return false;   // one of the screens above has it
    return true;
  }

 private:
  std::string name_;   // empty: every dialog the others do not take
  ItemNodes nodes_{*this};
  game::Surface surface_;
};

// A small window that is a short menu of its own: a title and a few controls, read as one list. The in-game Exit
// Game window (`ingame_resign_confirmation`, game/gui/frontend_ingame_menu.gui): "Save the game as autosave_exit",
// Exit to Main Menu, Exit to Desktop, Cancel. Escape is its Cancel.
class MenuDialogScreen : public ModelledScreen {
 public:
  MenuDialogScreen(std::string key, std::string surface, std::string view)
      : ModelledScreen(std::move(key), kLayer, std::move(surface)) {
    known_by({std::move(view)});
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    surface_ = surface;
    const std::vector<game::Item> items = game::items(surface_.widget);
    b.begin_stop("menu");
    for (std::size_t i = 0; i < items.size(); i++) {
      const game::Item& item = items[i];
      if (item.key.find("/header/") != std::string::npos) continue;   // the title: the screen's name
      if (item.kind == game::Kind::Button && item.label.empty() && item.key.rfind('/') == 0) continue;
      if (captions::is_caption(items, i)) continue;
      const std::string label = nodes_.label(items, i, current_frame());
      if (label.empty()) continue;
      b.add_item(ItemNodes::id(item, "menu_dialog:"), nodes_.node(surface_, item, label));
    }
  }

 private:
  ItemNodes nodes_{*this};
  game::Surface surface_;
};

}  // namespace

void register_dialogs(core::ScreenManager& screens) {
  for (const char* name : kDialogs)
    screens.register_screen(std::make_unique<DialogScreen>(name));
  screens.register_screen(std::make_unique<DialogScreen>(""));   // any other dialog
  screens.register_screen(std::make_unique<MenuDialogScreen>("exit_game", "ingame_resign_confirmation", "CResignConfirmationWindow"));
}

}  // namespace ck3::app
