// A county's window (`holding_view` in `windows_layer`, game/gui/window_county_view.gui; opened from a barony's
// link, a county's capital in its title's window). Known by its view, CHoldingView.
// build/research/title_holding_war_finders.md (2) has the file read whole.
//
// From the picture (2026-12-20, the walk save's Earldom of Thomond): the county's coat of arms and name, Customize,
// "Your County", Go to location, Back, Next holding, Close; the de jure lieges' coats of arms; the holder, the
// realm, culture and faith; five numbers named only by their tooltips (popular opinion, control, prosperity, the
// top production, the market's need); then tabs of the county's holdings (icons only: the holding's type), the
// chosen holding's name, Customize, Pin, its kind ("Your Castle Holding"), its districts (each named by its
// tooltip), and a column of numbers (winter, terrain, taxes, levies, supply...), again named by their tooltips.
//
// The model: three stops, as the window's rows read them (window_rows.h: a number named by its box's tooltip, a
// person with their opinion): the county (all above the tabs), the holdings (the tabs: the chosen one by the
// holding's name, shown beside them; the others by their place, "Holding 2", as the game writes nothing on them
// and has no tooltip for them), the holding (all below the tabs).
#include <memory>
#include <string>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "game/text.h"

namespace ck3::app {
namespace {

using game::Widget;

class HoldingViewScreen : public ModelledScreen {
 public:
  HoldingViewScreen() : ModelledScreen("holding_view", "windows_layer", "holding_view") { known_by({"CHoldingView"}); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    const Widget content = essential(window, "window_content");
    const Widget holding = content ? essential(content, "holding_info") : nullptr;
    if (!holding) return;
    holder_ = part(content, "holder_info");
    // the county: everything above the holding (its header, its lieges, its holder and numbers)
    b.begin_stop("county");
    for (Widget k : game::shown_children(content)) read_county(b, k, holding);
    // the holdings: the first box of the holding's part, its tabs; the rest is the chosen holding
    const std::vector<Widget> parts = game::shown_children(holding);
    if (parts.empty()) return;
    const Widget tabs = parts.front();
    b.begin_stop("holdings");
    const std::string chosen = parts.size() > 1 ? first_words(parts[1]) : std::string();
    int index = 0;
    for (Widget k : game::all_where(tabs, [](Widget w) { return game::is_button(w); })) {
      const game::Item item = rows_.item_of(k);
      ++index;
      const bool selected = item.selected.value_or(false);
      rows_.add(b, item,
                selected && !chosen.empty() ? chosen : loc::text("holding_view.holding", {{"index", std::to_string(index)}}));
    }
    b.begin_stop("holding");
    for (std::size_t i = 1; i < parts.size(); ++i) rows_.add_part(b, parts[i]);
  }

 private:
  // what is above the holding, each box read as the window's rows read it; the holder's box apart, or the holder's
  // row would take in the county's culture, faith and numbers beside it (a person's row is the largest box around the
  // portrait that holds no other)
  void read_county(core::GraphBuilder& b, Widget k, Widget holding) {
    if (k == holding) return;
    if (game::is_under(holding, k) || (holder_ && holder_ != k && game::is_under(holder_, k))) {
      for (Widget c : game::shown_children(k)) read_county(b, c, holding);
      return;
    }
    rows_.add_part(b, k);
  }

  // the first words shown in a box (the chosen holding's name, at the top of its part)
  static std::string first_words(Widget box) {
    for (Widget t : game::texts_under(box)) {
      std::string s = game::speakable(game::raw_text(t));
      if (!s.empty()) return s;
    }
    return {};
  }

  Widget holder_ = nullptr;
  WindowRows rows_{*this, "hv:"};
};

}  // namespace

void register_holding_view(core::ScreenManager& screens) { screens.register_screen(std::make_unique<HoldingViewScreen>()); }

}  // namespace ck3::app
