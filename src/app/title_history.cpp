// A title's history (`title_history_window` in `middle`, game/gui/window_title_history.gui; CTitleHistoryWindow;
// Title History on a title's view).
//
// From the picture: the header ("History of the Petty Kingdom of Munster", the title's coat of arms, Close), then
// the title's holders, newest first: each a box with the date it changed hands, the holder's portrait with the coat
// of arms of their realm, their name, how the title came to them ("Inherited", "Usurped", "Destroyed"), and their
// house's coat of arms and name.
//
// The model: a stop for the header; the holders, each a region: the holder (a person: name, age, how they relate to
// you, how the title came to them and when, how they died), the coat of arms of their realm, then their house as
// the window's rows. A
// holder's box with no one in it (the title destroyed) is its words. The list is a fixedgridbox, built whole (one
// entry per change of hands).
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "game/gui.h"
#include "game/scan.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

class TitleHistoryScreen : public ModelledScreen {
 public:
  TitleHistoryScreen() : ModelledScreen("title_history", "middle", "title_history_window"), rows_(*this, "th:") {
    known_by({"CTitleHistoryWindow"});
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget grid = essential(window, "characters_grid");
    if (!grid) return;
    rows_.begin(surface, current_frame());
    game::build_whole(grid);

    b.begin_stop("window");
    if (const Widget header = part(window, "header")) {
      rows_.add_part(b, header);
      b.note_reference(header);
    }
    b.note_reference(grid);
    rows_.add_part(b, window);   // anything else beside the list

    b.begin_stop("list");
    std::vector<game::GridItem> items = game::grid_items(grid);
    std::sort(items.begin(), items.end(), [](const game::GridItem& a, const game::GridItem& c) {
      return a.row != c.row ? a.row < c.row : a.column < c.column;
    });
    for (const game::GridItem& gi : items)
      if (gi.widget && !game::hidden(gi.widget)) holder(b, gi.widget);
    b.set_region(core::Key());
  }

 private:
  // One change of hands: how the title came to them and when, said with the holder; their realm and house after.
  void holder(core::GraphBuilder& b, Widget entry) {
    b.set_region(core::Key("th:" + game::path(rows_.surface().widget, entry)));
    const Widget date = part(entry, "date");
    const Widget state = part(entry, "title_state");
    const Widget name = Parts::optional(entry, "holder_name");   // hidden when no one held it (destroyed)
    const Widget house = Parts::optional(entry, "type");         // hidden with no house
    std::string when;
    for (Widget t : {state, date})
      if (t)
        if (const std::string s = said(t); !s.empty())
          when += (when.empty() ? std::string() : loc::current().punctuation().list) + s;
    for (Widget t : {date, state, name, house})
      if (t) b.note_reference(t);
    const std::vector<Widget> people = game::portraits_under(entry);
    if (!people.empty() && rows_.add_card(b, people.front(), entry, when)) return;
    if (!when.empty()) {
      // no one: the title's fate and its date, on the portrait's place
      rows_.add(b, rows_.item_of(date ? date : entry), when);
      if (!people.empty()) b.note_reference(people.front());
    }
    rows_.add_part(b, entry);
  }

  WindowRows rows_;
};

}  // namespace

void register_title_history(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<TitleHistoryScreen>());
}

}  // namespace ck3::app
