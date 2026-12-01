// The Paradox Account window (`login_window` in the `confirmation` layer; game/gui/pdx_account/login_window.gui).
// Opened by Account on the main menu.
//
// The window is five pages, one showing at a time, each with its own title: logging in (e-mail, password, Forgot
// password, Log in, and an offer to create an account), asking for a new password, the note that the mail was sent,
// the account (below), and changing the user name.
//
// From the picture of the account page: the title "Paradox Account" and a close button; "E-mail:" and the address
// with most of it starred out; "User name:" and the name, with a small picture button after it; a check box, "Use
// Steam to login automatically"; and at the bottom Close and Log out.
//
// Every page is small, so each is one list from top to bottom (.claude/rules/screens.md, "Small groups are flat"). The game lays
// a line out in pieces and the mod joins them the way they read: "E-mail", ":" and the address are one row; a
// field is named by the caption over it and a check box by the text after it; the picture button after the user
// name gets the game's own words for what it does. The title is the list's name and Escape the close button.
// Only the account page has been seen (looking at the others means logging the player out).
#include <memory>

#include "app/screens.h"
#include "app/modelled_screen.h"
#include "core/graph_builder.h"
#include "core/loc.h"

namespace ck3::app {
namespace {

using game::Widget;

constexpr const char* kLayer = "confirmation";
constexpr const char* kSurface = "login_window";

bool is_colon(const std::string& s) { return s == ":" || s == "\xEF\xBC\x9A"; }

class AccountScreen : public ModelledScreen {
 public:
  AccountScreen() : ModelledScreen("account", kLayer, kSurface) { known_by({"account"}); }
  // The window has no name of its own to say: each of its pages announces itself by its title (see below).
  std::string screen_name() const override { return {}; }
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [this] {
               const game::Surface s = surface_now();
               const Widget close = game::is_widget(s.widget) ? part(s.widget, "button_close") : nullptr;
               if (close && game::is_button(close) && !game::disabled(close)) game::click(close);
             }}};
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    surface_ = surface;
    const Widget window = surface.widget;
    const Widget title = need(window, "header_text");
    const Widget header = title ? game::parent(title) : nullptr;
    const Widget page = header ? game::parent(header) : nullptr;
    if (!page) return;   // need() has said so
    const std::string base = game::path(window, page);
    const bool account = game::name(page) == "account_info";
    // Keys carry the page: each page is its own list, and focus starts at its top.
    const std::string prefix = "account:" + game::name(page) + ":";

    std::vector<game::Item> items;
    for (game::Item& item : game::items(page)) {
      if (game::is_under(item.widget, header)) continue;
      if (item.kind == game::Kind::Text && item.label.empty()) continue;   // an error line with no error in it
      item.key = base + item.key;
      items.push_back(std::move(item));
    }

    // The page's title is the list's name and not the screen's: the window stays while its pages change, and a
    // new page then announces itself by its title the way a new screen does.
    b.begin_stop("page").push_context(game::label_of(title));
    for (std::size_t i = 0; i < items.size(); i++) {
      game::Item& item = items[i];
      if (item.kind == game::Kind::Text) {
        // "E-mail", ":" and the starred address are three texts and one line.
        std::string line = item.label;
        std::size_t last = i;
        while (last + 1 < items.size() && items[last + 1].kind == game::Kind::Text && is_colon(items[last + 1].label)) {
          line += items[last + 1].label;
          last++;
          if (last + 1 < items.size() && items[last + 1].kind == game::Kind::Text) {
            line += loc::current().punctuation().words + items[last + 1].label;
            last++;
          }
        }
        // A caption over a field is the field's name, not a row.
        if (last == i && captions::is_caption(items, i)) continue;
        i = last;
        b.add_item(ItemNodes::id(item, prefix), nodes_.node(surface_, item, line));
        continue;
      }
      std::string label = nodes_.label(items, i, current_frame());
      // The picture button after the user name opens the page that changes it; the game has words for that and
      // shows them nowhere (the button has no tooltip).
      if (label.empty() && account && item.kind == game::Kind::Button)
        label = game::speakable(game::localize("POPS_LOGIN_CHANGE_USERNAME"));
      b.add_item(ItemNodes::id(item, prefix), nodes_.node(surface_, item, label));
    }
    b.pop_context();
  }

 private:
  ItemNodes nodes_{*this};
  game::Surface surface_;
};

}  // namespace

void register_account(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<AccountScreen>());
}

}  // namespace ck3::app
