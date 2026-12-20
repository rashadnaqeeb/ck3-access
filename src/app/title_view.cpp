// A title's window (`title_view_window` in `middle`, game/gui/window_title.gui; opened from a title's coat of arms).
// Known by its view, CTitleViewWindow. build/research/title_holding_war_finders.md (1) has the file read whole.
//
// From the picture (2026-12-20, the walk save's Petty Kingdom of Munster): the title's coat of arms and name, its
// rank, Customize, Pin, Me, Back and Close; "Your Title" and the border wars policy; Claimants and Title History;
// "De Jure Part of:" with the coats of arms of the titles above; tabs (De Jure, Title Allegiance) only when some
// vassal swears allegiance to the title; the de jure counties grouped by whose realm they are in; the de jure
// capital; Beseech a Title, Add Succession Law, Destroy; the current holder; the line of succession.
//
// The model, in the game's order as the window's rows read it (window_rows.h: a person with their opinion, a coat
// of arms by its tooltip, a title's name beside its coat of arms not read twice): the title (the header), the tabs,
// the de jure vassals (each group's "Inside ..." a heading: a context and a region), the rest (the capital, the
// actions, the holder and the line of succession).
#include <memory>
#include <string>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"

namespace ck3::app {
namespace {

using game::Widget;

class TitleViewScreen : public ModelledScreen {
 public:
  TitleViewScreen() : ModelledScreen("title_view", "middle", "title_view_window") { known_by({"CTitleViewWindow"}); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    const Widget main = essential(window, "title_view_main_tab");
    if (!main) return;
    header_ = part(main, "header_area");
    tabs_ = Parts::optional(main, "tabs");   // only when a vassal swears allegiance to the title
    vassals_ = Parts::optional(main, "dejure_tab_contents");   // not for a mercenary company or a holy order
    rest_started_ = false;
    read(b, main);
  }

 private:
  bool special(Widget w) const { return w && (w == header_ || w == tabs_ || w == vassals_); }

  void read(core::GraphBuilder& b, Widget part) {
    for (Widget k : game::shown_children(part)) {
      if (k == header_) {
        b.begin_stop("title");
        rows_.add_part(b, k);
      } else if (k == tabs_) {
        b.begin_stop("tabs");
        rows_.add_part(b, k);
      } else if (k == vassals_) {
        b.begin_stop("vassals");
        rows_.add_headed_part(b, k);
      } else if (game::first_where(k, [this](Widget w) { return special(w); })) {
        read(b, k);
      } else {
        if (!rest_started_) b.begin_stop("holder");
        rest_started_ = true;
        rows_.add_part(b, k);
      }
    }
  }

  Widget header_ = nullptr, tabs_ = nullptr, vassals_ = nullptr;
  bool rest_started_ = false;
  WindowRows rows_{*this, "tv:"};
};

}  // namespace

void register_title_view(core::ScreenManager& screens) { screens.register_screen(std::make_unique<TitleViewScreen>()); }

}  // namespace ck3::app
