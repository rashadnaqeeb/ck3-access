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
// and has no tooltip for them), the holding (all below the tabs). Enter on a district clicks its `district_button`,
// which opens a panel beside the window: a fourth stop, named by the panel's header.
#include <memory>
#include <string>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "core/message_builder.h"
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
    // a district is read by its slot (its tooltip and words) and clicked on the button covering it, which opens the
    // window's construction panel for it (`district_button`, `GUIDistrictItem.OnClick`; the slot has no click)
    for (std::size_t i = 1; i < parts.size(); ++i)
      for (Widget d : game::every_where(parts[i], [](Widget w) { return game::is_button(w) && game::name(w) == "district_button"; }))
        if (const Widget slot = game::parent(d); slot && game::is_button(slot)) rows_.press_instead(slot, d);
    for (std::size_t i = 1; i < parts.size(); ++i) rows_.add_part(b, parts[i]);
    read_panel(b, window);
  }

  // The county window has no title of its own (its first row, the county, says it); the panel's `header_text` is
  // the panel's.
  std::string screen_name() const override { return {}; }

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

  // The panel beside the window that a district opens (`window_county_sub_window`, shown while
  // HoldingView.IsBuildingTracksViewShown): a district's buildings and their upgrades, or "Construct New District"
  // and its kinds. A window of its own inside the county's, unnamed; a stop named by its header ("Villages
  // District"), read as the fallback reads it.
  void read_panel(core::GraphBuilder& b, Widget window) {
    for (Widget k : game::shown_children(window)) {
      if (!game::is_window(k)) continue;
      const Widget title = part(k, "header_text");
      const std::string said = title ? game::label_of(title) : std::string();
      b.begin_stop("panel");
      if (!said.empty()) {
        b.push_context(said);
        b.note_reference(title);
      }
      name_pictures(b, k);
      // its Back (a building's choice, back to its district) and Close last: what the panel is for comes first
      const Widget back = Parts::optional(k, "button_back");   // shown only while choosing a building
      const Widget close = part(k, "button_close");
      for (Widget w : {back, close})
        if (w) b.note_reference(w);
      rows_.add_part(b, k);
      for (Widget w : {back, close})
        if (w && !game::hidden(w)) {
          const game::Item item = rows_.item_of(w);
          rows_.add(b, item, rows_.nodes().label(item, rows_.frame()));
        }
      if (!said.empty()) b.pop_context();
      return;
    }
  }

  // Construct New District's kinds are pictures with no words (a tooltip only in debug mode): each is named as the
  // panel names the chosen one, from its own data. Its potential buildings, pictures too, are one row after their
  // heading ("Potential Buildings, Assay, Mint"). Parts only that page has (Parts::optional: the district page lacks
  // them).
  void name_pictures(core::GraphBuilder& b, Widget panel) {
    if (const Widget kinds = Parts::optional(panel, "potential_district_icons"))
      for (Widget k : game::all_where(kinds, [](Widget w) { return game::is_button(w); }))
        rows_.name_instead(k, rows_.evaluated(k, "[DistrictType.CalcTriggeredNameNoTooltip( HoldingView.GetProvince )]"));
    // Construct New Building's buildings (those that can be built, then, unfolded, those that could be later)
    if (const Widget buildings = Parts::optional(panel, "potential_building_icons"))
      for (Widget k : game::all_where(buildings, [](Widget w) { return game::is_button(w); }))
        if (game::name(k) != "collapse_future_buildings")
          if (std::string said = rows_.evaluated(k, "[GUIPotentialItem.GetBuilding.CalcTriggeredNameNoTooltip( HoldingView.GetProvince )]");
              !said.empty())
            rows_.name_instead(k, std::move(said));
    for (Widget list : game::every_where(panel, [](Widget w) { return game::name(w) == "potential_buildings"; })) {
      const std::vector<Widget> kids = game::shown_children(list);
      if (kids.size() < 2 || !game::is_text(kids.front())) continue;
      core::MessageBuilder m;
      m.list_item().fragment(game::speakable(game::raw_text(kids.front())));
      int named = 0;
      for (std::size_t i = 1; i < kids.size(); ++i)
        for (Widget item : game::shown_children(kids[i])) {
          const std::string said = rows_.evaluated(item, "[BuildingType.CalcTriggeredNameNoTooltip( Province.Self )]");
          if (said.empty()) continue;
          m.list_item().fragment(said);
          ++named;
        }
      if (named == 0) continue;
      rows_.name_instead(kids.front(), m.build());
      for (std::size_t i = 1; i < kids.size(); ++i) b.note_reference(kids[i]);
    }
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
