// The Faith window (`faith_window` in `middle`, game/gui/window_faith.gui; Alt+R, or a faith's name). Known by its
// view, CFaithWindow.
//
// From the picture (2026-12-20, the walk save's Insularism): the header (the faith's name, "Branched Rite", "Your
// Rite", Go to player character, Close, Expand); the faith it belongs to ("Catholic Faith", its fervor "44%" with an
// arrow, Faith Details); the tabs Beliefs, Holy Orders and Holy Sites. Beliefs: Divergence 37% with a bar, Spiritual
// Fulfillment "Penitent" with a ring; the Head of Faith and the Head of Rite, each a portrait with buttons for the
// religious interactions and a coat of arms; "Core Tenets" over three cards; Sins and Virtues, two rows of trait
// icons; the doctrines under their headings (Main Doctrines six icons with their names; Special; Marriage, Crime and
// Clergy as pairs of a doctrine's kind and its value, "Marriage Type" over "Monogamous"); Modify Rite.
//
// The model: the faith (the header and the faith line), the tabs, then the open tab read down its tree
// (`read`): a text alone before a list heads it (a context, and a region for Ctrl+Up and Ctrl+Down); a card, a
// doctrine or a doctrine's kind and value one row, its words together, its tooltip on Space; a sin or a virtue by
// its tooltip, under "Sins" or "Virtues"; the heads of faith and rite as people under their words ("Head of
// Faith"). Holy Orders: each order (its rite's divergence named), then its leader, then its interactions. Holy
// Sites as the window's rows read them. The doctrines' grids are built whole (they sit in a scroll area).
#include <memory>
#include <string>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "core/game_text.h"
#include "core/message_builder.h"

namespace ck3::app {
namespace {

using game::Widget;

class FaithScreen : public ModelledScreen {
 public:
  FaithScreen() : ModelledScreen("faith", "middle", "faith_window") { known_by({"CFaithWindow"}); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    reader_.begin();
    const Widget window = surface.widget;
    const Widget tabs = essential(window, "tabs");
    if (!tabs) return;
    const Widget column = game::parent(tabs);
    b.begin_stop("faith");
    bool past_tabs = false;
    for (Widget k : game::shown_children(column)) {
      if (k == tabs) {
        b.begin_stop("tabs");
        rows_.add_part(b, tabs);
        b.begin_stop("tab");
        b.set_region(core::Key("fa:top"));   // the rows above the first heading: Ctrl+Down leaves them
        past_tabs = true;
        continue;
      }
      if (!past_tabs) { rows_.add_part(b, k); continue; }
      // the doctrines' groups are fixed grids in a scroll area, built only where in view: built whole (a few each)
      for (Widget grid : game::all_where(k, [](Widget w) { return game::is_grid(w); })) game::build_whole(grid);
      reader_.read(b, k);
      reader_.finish(b);
      rows_.add_part(b, k);   // what the reading below did not take
    }
  }

 private:
  static std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

  // The game's names for the sins and the virtues (their game concepts, as the window prints them over the icons).
  static std::string concept_word(const char* name) {
    return game::speakable(game::localize(std::string("game_concept_") + name));
  }
  // The box of the two words over the icons: said with the icons instead.
  static bool is_sins_caption(Widget box) {
    const std::vector<Widget> texts = game::texts_under(box);
    if (texts.empty() || game::first_where(box, [](Widget w) { return game::is_button(w); })) return false;
    const std::string sins = concept_word("sins"), virtues = concept_word("virtues");
    for (Widget t : texts)
      if (said(t) != sins && said(t) != virtues) return false;
    return true;
  }
  static std::string icon_caption(Widget box) {
    const std::string name = game::name(box);
    return name == "sins" || name == "virtues" ? concept_word(name.c_str()) : std::string();
  }

  WindowRows rows_{*this, "fa:"};
  TreeReader reader_ = [this] {
    TreeReader r(rows_, "fa:");
    r.icon_row_caption = icon_caption;
    r.said_elsewhere = is_sins_caption;
    return r;
  }();
};

}  // namespace

void register_faith(core::ScreenManager& screens) { screens.register_screen(std::make_unique<FaithScreen>()); }

}  // namespace ck3::app
