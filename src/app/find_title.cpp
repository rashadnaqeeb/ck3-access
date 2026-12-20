// The Find Title window (`find_title_view` in `middle`, game/gui/window_find_title.gui; the key V). Known by its view,
// CFindTitleView. build/research/title_holding_war_finders.md (5) has the file read whole.
//
// From the picture (2026-12-20, "munster" typed): the header (Find Title, Close), a search field, and the titles whose
// names match, each a button with its coat of arms and its name (greyed when no one holds it), pressed in for the
// title whose window is open. Enter in the field opens the first match (the game's own); Enter on a title opens its
// window.
//
// The model: two stops: the search (the header and the field) and the titles (as the window's rows read them; the
// list is built whole, every match a widget).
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

class FindTitleScreen : public ModelledScreen {
 public:
  FindTitleScreen() : ModelledScreen("find_title", "middle", "find_title_view") { known_by({"CFindTitleView"}); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    const Widget titles = essential(window, "title_grid");
    if (!titles) return;
    b.begin_stop("search");
    // the field has no words of its own: the window's title names it
    if (const Widget input = part(window, "input")) {
      const Widget title = Parts::optional(window, "header_text");   // the header a mod may drop
      rows_.add(b, rows_.item_of(input), title ? game::speakable(game::raw_text(title)) : std::string());
      if (title) b.note_reference(title);
    }
    for (Widget k : game::shown_children(window)) read_search(b, k, titles);
    b.begin_stop("titles");
    rows_.add_part(b, titles);
  }

 private:
  void read_search(core::GraphBuilder& b, Widget k, Widget titles) {
    if (k == titles) return;
    if (game::is_under(titles, k)) {
      for (Widget c : game::shown_children(k)) read_search(b, c, titles);
      return;
    }
    rows_.add_part(b, k);
  }

  WindowRows rows_{*this, "ft:"};
};

}  // namespace

void register_find_title(core::ScreenManager& screens) { screens.register_screen(std::make_unique<FindTitleScreen>()); }

}  // namespace ck3::app
