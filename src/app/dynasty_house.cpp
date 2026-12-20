// The House window (`dynasty_house_view` in `middle`, game/gui/window_dynasty_house.gui; a house's name, the
// character window's House). Known by its view, CDynastyHouseView.
//
// From its tree (2026-12-20, the walk save's House Briain): the house's coat of arms, its name, Customize House, Go
// to player character, Show previous view, Close; "Your House", when it was founded, its motto; its head (their
// name, "This is you", their strength, their heir, their portrait) and Living Members; the tabs Dynasty and House
// Relations (with a count); on Dynasty the dynasty's coat of arms and name, Customize Dynasty, its head, its
// splendor, the dynasty tree, members and houses, its legacies.
//
// The model: the house (its coat of arms by its tooltip, then the rest read down its tree, tree_reader.h: a
// person's row only their portrait's own box, so the words around it stay rows), the tabs, the open tab read the
// same way; and the dynasty's houses (`houses_list`, a panel the Dynasty tab's "2 Houses" opens beside the window)
// as a stop of its own, focus going there when it opens and back when it closes.
#include <memory>
#include <optional>
#include <string>

#include "app/app.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "game/gui.h"

namespace ck3::app {
namespace {

using game::Widget;

class DynastyHouseScreen : public ModelledScreen {
 public:
  DynastyHouseScreen() : ModelledScreen("dynasty_house", "middle", "dynasty_house_view") {
    known_by({"CDynastyHouseView"});
  }

 protected:
  // where focus was while the panel was closed (asked between renders: during one the navigator has no row)
  void on_update() override {
    if (!houses_open_) back_ = focused_row();
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    reader_.begin();
    const Widget house = essential(surface.widget, "house");
    if (!house) return;
    b.begin_stop("house");
    bool past_tabs = false;
    for (Widget k : game::shown_children(house)) {
      if (!past_tabs && Parts::optional(k, "tab_name")) {   // the row of tabs: each tab holds its name
        b.begin_stop("tabs");
        rows_.add_part(b, k);
        b.begin_stop("tab");
        b.set_region(core::Key("dh:top"));
        past_tabs = true;
        continue;
      }
      if (!past_tabs) {
        coats(b, k);
        reader_.read(b, k);
        reader_.finish(b);
        rows_.add_part(b, k);
        continue;
      }
      reader_.read(b, k);
      reader_.finish(b);
      rows_.add_part(b, k);
    }
    // the dynasty's houses (its "2 Houses"), a panel beside the window: a stop of its own, focus there while it shows
    const Widget houses = part(surface.widget, "houses_list");
    if (houses) {
      b.begin_stop("houses");
      if (const Widget header = part(houses, "header")) {
        rows_.add_part(b, header);
        b.note_reference(header);
      }
      // the sort dropdown has no caption of its own (the header's "Houses" is before it): the game's "Sort by"
      if (const Widget sort = game::first_where(houses, [](Widget w) { return game::is_dropdown(w); })) {
        rows_.add(b, rows_.item_of(sort), game::speakable(game::localize("sort_by")));
        b.note_reference(sort);
      }
      rows_.add_part(b, houses);   // the sort, then each house: its name, branch, head, members, founding, strength
      if (!houses_open_) {
        focus_stop(core::Key("houses"));
      }
    } else if (houses_open_) {
      if (back_) focus_row(*back_);
    }
    houses_open_ = houses != nullptr;
  }

 private:
  // A coat of arms drawn as a frame button (`house_frame`) in a button group whose tooltip names it.
  void coats(core::GraphBuilder& b, Widget part) {
    for (Widget w : game::every_where(part, [](Widget x) { return game::name(x) == "house_frame"; }))
      rows_.add_tip(b, game::parent(w));
  }

  WindowRows rows_{*this, "dh:"};
  bool houses_open_ = false;
  std::optional<core::ControlId> back_;   // the row focus was on when the houses opened
  TreeReader reader_{rows_, "dh:"};
};

}  // namespace

void register_dynasty_house(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<DynastyHouseScreen>());
}

}  // namespace ck3::app
