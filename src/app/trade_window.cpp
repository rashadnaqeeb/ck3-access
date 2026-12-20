// The Trade window (`trade_window` in `windows_layer`, game/gui/window_trade.gui; F5, CTradeWindow).
//
// From the picture: the header and the tabs (Trade Routes; Trade Experience for a merchant; Client Merchants for a
// landed ruler). Trade Routes: a merchant's limits (icons with numbers), the distribution routes with Automate and
// Create Route, the commissioned routes, then the player's markets, each a button with its name and the goods its
// holdings lack ("Unmet Needs:" and an icon per good). Client Merchants: Entice Merchants and Sponsor Merchant, then
// "Client Merchants", "Sorted by Company Size" and a card per client: their portrait with their company's coat of
// arms and their opinion, their name, the company's size, the tax they pay and the interactions (Impose Contract
// Change, Grant Merchant Charter, Commission Trade Route). A list of traders and a leaderboard open over the window.
//
// The model: a stop for the header and the tabs; a stop for the tab's own rows; on Client
// Merchants, a stop of the clients, each a region: the person (their company after), then the card's rows; a panel
// open over the window, a stop with focus while it shows.
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "game/gui.h"
#include "game/scan.h"

namespace ck3::app {
namespace {

using game::Widget;

class TradeWindowScreen : public ModelledScreen {
 public:
  TradeWindowScreen() : ModelledScreen("trade", "windows_layer", "trade_window"), rows_(*this, "tw:") {
    known_by({"CTradeWindow"});
  }

 protected:
  void on_update() override {
    if (!was_open_) back_ = focused_row();
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget header = essential(window, "header");
    if (!header) return;
    rows_.begin(surface, current_frame());
    const Widget box = game::parent(header);

    b.begin_stop("window");
    rows_.add_part(b, header);
    b.note_reference(header);
    // the tabs: the box of buttons named by their `tab_name`
    std::vector<Widget> content;
    for (Widget k : game::shown_children(box)) {
      if (k == header) continue;
      if (!game::named_under(k, "tab_name").empty() && game::texts_under(k).size() == game::named_under(k, "tab_name").size()) {
        rows_.add_part(b, k);
        continue;
      }
      content.push_back(k);
    }

    // the panels over the window (the traders, the leaderboard): the window's other boxes with words
    Widget panel = nullptr;
    for (Widget k : game::shown_children(window))
      if (!game::is_under(header, k) && !game::texts_under(k).empty()) panel = k;

    Widget list = nullptr;
    b.begin_stop("tab");
    for (Widget k : content) {
      if (!list) list = Parts::optional(k, "character_list");   // the clients (only on Client Merchants)
      if (list) b.note_reference(list);
      rows_.add_part(b, k);
    }
    if (list) {
      b.begin_stop("list");
      const Widget grid = Parts::optional(list, "characters_grid");
      for (Widget entry : game::shown_children(grid ? grid : list)) {
        b.set_region(core::Key("tw:" + game::path(window, entry)));
        const std::vector<Widget> people = game::portraits_under(entry);
        if (people.empty() || !rows_.add_card(b, people.front(), entry)) rows_.add_part(b, entry);
      }
      b.set_region(core::Key());
      rows_.add_part(b, list);   // what the cards did not take
    }

    const bool open = panel != nullptr;
    if (open) {
      b.begin_stop("panel");
      rows_.add_part(b, panel);
      if (!was_open_) focus_stop(core::Key("panel"));
    } else if (was_open_) {
      if (back_) focus_row(*back_);
      else focus_stop(core::Key("tab"));
    }
    was_open_ = open;
  }

 private:
  WindowRows rows_;
  bool was_open_ = false;
  std::optional<core::ControlId> back_;   // the row focus was on when the panel opened
};

}  // namespace

void register_trade_window(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<TradeWindowScreen>());
}

}  // namespace ck3::app
