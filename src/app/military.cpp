// The Military window (`military_view` in `windows_layer`, game/gui/window_military.gui; F3). Known by its view,
// CMilitaryView. build/research/intrigue_factions_military.md (3) has the file read whole.
//
// From the picture (2026-12-20, the walk save's petty king): "Military" with, in its header, Automated Armies and
// its settings, Raise All Armies and Disband All; tabs (Your Armies, Mercenaries; an administrative ruler's
// provincial armies between them); the tab's body (Your Armies: total soldiers, the levies and the knights as two
// big buttons, the men-at-arms regiments as tiles, Create Men-at-Arms Regiment); under it the rally points, monthly
// reinforcement and the maintenance.
//
// The model: three stops, the window's own buttons ("military"), the tabs, the tab ("armies"; everything after the
// tabs), each read as the window's rows read them (window_rows.h: "Men-at-Arms: 1/5", a number named by its box's
// tooltip). The regiments' list is built whole (the game builds the tiles in view only). A regiment's tile is a
// row: its type (its tooltip's first line), its soldiers, cost and size; Enter opens the regiment's own window.
#include <memory>
#include <string>
#include <vector>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "core/message_builder.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"

namespace ck3::app {
namespace {

using game::Widget;

class MilitaryScreen : public ModelledScreen {
 public:
  MilitaryScreen() : ModelledScreen("military", "windows_layer", "military_view") { known_by({"CMilitaryView"}); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    // the regiments: a short list, whole
    tiles_ = part(window, "tutorial_maa_tiles");
    if (tiles_)
      for (Widget grid : game::all_where(tiles_, [](Widget w) { return game::is_grid(w); })) game::build_whole(grid);
    tabs_ = game::first_where(window, [](Widget w) { return is_tab_row(w); });
    b.begin_stop("military");
    past_tabs_ = false;
    read(b, window);
  }

 private:
  // A row of tabs: two or more buttons side by side, nothing else shown in the box, each a tab (`button_tab`, its
  // words in a `tab_name` text). Which is chosen is not always a pressed-in state (the Mercenaries tab's is not).
  static bool is_tab_row(Widget box) {
    const std::vector<Widget> kids = game::shown_children(box);
    if (kids.size() < 2) return false;
    for (Widget k : kids)
      if (!game::is_button(k) || !game::find(k, "tab_name")) return false;   // lint: any (a test)
    return true;
  }

  void read(core::GraphBuilder& b, Widget part) {
    for (Widget k : game::shown_children(part)) {
      if (game::name(k) == "header_text" || game::name(k) == "button_close") { b.note_reference(k); continue; }
      if (k == tabs_) {
        b.begin_stop("tabs");
        rows_.add_part(b, k);
        b.begin_stop("armies");
        past_tabs_ = true;
      } else if (tabs_ && game::is_under(tabs_, k)) {
        read(b, k);
      } else if (k == tiles_) {
        regiments(b, k);
      } else if (tiles_ && game::is_under(tiles_, k)) {
        read(b, k);
      } else if (!past_tabs_ && has_close(k)) {
        // the header: its title (the window's name, said on opening) and Close noted, its buttons read
        const std::vector<Widget> texts = game::texts_under(k);
        if (!texts.empty() && !game::is_button(game::parent(texts.front()))) b.note_reference(texts.front());
        read(b, k);
      } else {
        rows_.add_part(b, k);
      }
    }
  }

  // The men-at-arms regiments: each tile (`maa_entry`) a row named by its tooltip's first line (the type, "Light
  // Footmen": the tooltip widget is on the tile's box), then its words; Enter presses the full-size button laid over
  // the tile (`Regiment.ToggleMaaView`, the last wordless button directly in it: the tile's own button does nothing).
  void regiments(core::GraphBuilder& b, Widget tiles) {
    for (Widget entry : game::every_where(tiles, [](Widget w) { return game::name(w) == "maa_entry"; })) {
      const Widget tile = game::parent(entry);
      Widget press = entry;
      for (Widget k : game::shown_children(entry))
        if (game::is_button(k) && game::texts_under(k).empty()) press = k;
      const game::Item item = rows_.item_of(entry);
      const std::string type = rows_.nodes().tip_line(game::path(rows_.surface().widget, tile), tile, rows_.frame());
      core::MessageBuilder m;
      if (!type.empty()) m.list_item().fragment(type);
      if (!item.label.empty()) m.list_item().fragment(item.label);
      RowExtras extras;
      extras.tooltip_from = tile;
      extras.named_from = type;
      rows_.add(b, rows_.item_of(press), m.build(), extras);
      b.note_reference(entry);
    }
    rows_.add_part(b, tiles);   // anything else among the tiles
  }

  static bool has_close(Widget w) { return game::find(w, "button_close") != nullptr; }   // lint: any (a test)

  Widget tabs_ = nullptr, tiles_ = nullptr;
  bool past_tabs_ = false;
  WindowRows rows_{*this, "ml:"};
};

}  // namespace

void register_military(core::ScreenManager& screens) { screens.register_screen(std::make_unique<MilitaryScreen>()); }

}  // namespace ck3::app
