// An activity's guest list (`activity_guest_list` in `middle`, game/gui/window_activity_guest_list.gui;
// CActivityGuestListWindow): Other Guests on a feast's planner page, or the guests of an activity under way.
//
// From the picture (a feast being planned, 2026-12-21): on the left the title ("Feast Guests") and what guests do,
// "Guest Categories" over a grid of category buttons (Friends, Close Family, Vassals, Rivals...: lit when invited, a
// click invites or leaves out the category), then the special guests ("Honorary Guest" over a portrait, or over an
// empty slot that starts choosing one); on the right "Invite Activity Guests using the Guest Categories" over the
// list of characters invited (the shared character table, with its filters and sort).
//
// One stop for the window, read down the tree (the categories as an entry list, each "selected" when invited); an
// empty special guest's slot is named by the special guest's own caption ("Honorary Guest"); the list of guests is a
// stop of its own, the shared character table (character_table.h).
#include <memory>
#include <string>
#include <vector>

#include "app/character_table.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "core/loc.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

class GuestListScreen : public ModelledScreen {
 public:
  GuestListScreen() : ModelledScreen("activity_guests", "middle", "activity_guest_list") {
    known_by({"CActivityGuestListWindow"});
    reader_.read_own = [this](core::GraphBuilder& b, Widget box) {
      for (const CharacterTable::Found& f : lists_)
        if ((f.area ? f.area : f.grid) == box) {
          b.begin_stop("guests");
          table_.emit(b, rows_.surface(), f, "ag:list", {}, &parts());
          return true;
        }
      return false;
    };
  }

  void on_update() override { table_.update(); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    reader_.begin();
    lists_ = CharacterTable::find(surface.widget);
    b.begin_stop("window");
    if (const Widget header = Parts::optional(surface.widget, "header")) {   // a window may have none
      rows_.add_part(b, header);
      b.note_reference(header);
    }
    // an empty special guest's slot (`empty_slot`, a button with no words; a click starts choosing one): named by
    // the words over it, the special guest's kind ("Honorary Guest"), which are then not a row of their own
    for (const Widget slot : game::every_where(surface.widget, [](Widget w) {
           return game::is_button(w) && game::name(w) == "empty_slot";
         })) {
      Widget caption = nullptr;
      for (Widget p = game::parent(slot); p && p != surface.widget && !caption; p = game::parent(p))
        for (const Widget t : game::texts_under(p))
          if (!game::is_under(t, slot) && !said(t).empty()) { caption = t; break; }
      if (!caption) continue;
      rows_.name_instead(slot, said(caption));
      b.note_reference(caption);
    }
    reader_.read(b, surface.widget);
    reader_.finish(b);
    rows_.add_part(b, surface.widget);   // what the reading did not take
  }

 private:
  WindowRows rows_{*this, "ag:"};
  TreeReader reader_{rows_, "ag:"};
  CharacterTable table_{*this};
  std::vector<CharacterTable::Found> lists_;
};

}  // namespace

void register_guest_list(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<GuestListScreen>());
}

}  // namespace ck3::app
