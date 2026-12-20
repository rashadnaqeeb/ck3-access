// A war's window (`war_overview_window` in `middle`, game/gui/window_war_overview.gui; opened from a war in progress).
// Known by its view, CWarOverviewWindow. build/research/title_holding_war_finders.md (3) has the file read whole.
//
// From the picture (2026-12-20, the walk save with a war declared on Earl Muiredach of Desmond): a side on each
// hand (its war leader, Attackers or Defenders, the realm, its soldiers, Allies (N) opening a list of the side, the
// Pope's requests); in the middle the war's name, Close, when it started and the casus belli's icon, the war score
// and its four parts (objectives, battles, occupation, prisoners: numbers named only by their tooltips), a bar from
// -100 to +100 (the war score again), the losses on each side, then the peace tabs (Surrender, White Peace, Enforce
// Demands) and, once one is chosen, above them: hostages to offer and demand, what it brings, the answer it would
// get and the button that offers it.
//
// The model: four stops, as the window's rows read them (window_rows.h: a person, a number named by its box's
// tooltip): the war (its header, the score, the losses), the peace (the tabs, then what the chosen one brings), the
// left side and the right side (each under its own heading, "Attackers": a context; its list of allies with it when
// open).
#include <memory>
#include <string>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "game/text.h"

namespace ck3::app {
namespace {

using game::Widget;

class WarOverviewScreen : public ModelledScreen {
 public:
  WarOverviewScreen() : ModelledScreen("war_overview", "middle", "war_overview_window") { known_by({"CWarOverviewWindow"}); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    const Widget center = essential(window, "center_panel_contents");
    const Widget score = center ? essential(center, "war_score_details") : nullptr;
    const Widget left_info = essential(window, "attackers_info_left");
    const Widget right_info = essential(window, "defenders_info_right");
    if (!score || !left_info || !right_info) return;
    const Widget tabs = part(center, "tab_buttons");

    // the war: its name, when it started, the score (the bar from -100 to +100 is the score drawn), the losses
    b.begin_stop("war");
    if (const Widget bar = part(score, "score_progress")) b.note_reference(bar);
    rows_.add_part(b, score);
    // what peace on the chosen tab brings (hostages, the terms, the answer, the button) is drawn above the tabs:
    // read after them
    Widget terms = nullptr;
    for (Widget k : game::shown_children(center))
      if (k != score && k != tabs && game::first_where(k, [](Widget w) { return game::name(w) == "effects_text"; }))
        terms = k;
    for (Widget k : game::shown_children(center))
      if (k != score && k != tabs && k != terms) rows_.add_part(b, k);
    b.begin_stop("peace");
    if (tabs) rows_.add_part(b, tabs);
    if (terms) rows_.add_part(b, terms);

    // each side under its heading, with its list of allies when open
    side(b, "left", left_info, Parts::optional(window, "allies_list_left"));     // shown by its Allies button
    side(b, "right", right_info, Parts::optional(window, "allies_list_right"));  // the same
  }

 private:
  void side(core::GraphBuilder& b, const char* stop, Widget info, Widget allies) {
    // the side's whole panel: the box around its info that holds no other side's
    Widget panel = info;
    for (Widget p = game::parent(info); p && p != rows_.surface().widget; p = game::parent(p)) {
      if (game::find(p, "attackers_info_left") && game::find(p, "defenders_info_right")) break;   // lint: any (a test)
      panel = p;
    }
    b.begin_stop(stop);
    std::string heading;
    for (Widget t : game::texts_under(info)) {
      heading = game::speakable(game::raw_text(t));
      if (!heading.empty()) {
        b.note_reference(t);
        break;
      }
    }
    if (!heading.empty()) b.push_context(heading);
    // the war leader first, nothing around the picture theirs (the box around it holds the whole side)
    if (const std::vector<Widget> people = game::portraits_under(panel); !people.empty())
      rows_.add_person(b, people.front(), people.front());
    rows_.add_part(b, panel);
    // which side is the stronger: an icon with only a tooltip (on the right side's panel)
    if (const Widget balance = Parts::optional(panel, "icon_strength_balance")) rows_.add_tip(b, balance);
    if (allies) rows_.add_part(b, allies);
    if (!heading.empty()) b.pop_context();
  }

  WindowRows rows_{*this, "wo:"};
};

}  // namespace

void register_war_overview(core::ScreenManager& screens) { screens.register_screen(std::make_unique<WarOverviewScreen>()); }

}  // namespace ck3::app
