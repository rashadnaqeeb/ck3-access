// Arrange Marriage (`marriage_interaction_window` in `middle`, game/gui/interaction_marriage.gui; Find Spouse in the
// character window, the Arrange Marriage interaction, CMarriageInteractionWindow).
//
// From the picture: the header; the two to be married side by side, each a portrait over "Spouse" (the one married
// off with their realm's coat of arms; the other an empty silhouette until someone is picked), buttons to change
// either, and Clear Character. Until someone is picked: the Matrilineal and Grand Wedding check boxes, the prompt
// ("Choose someone for you to marry") and the list of candidates (lists.gui's header: filters, sort, skills). Once
// picked: the prestige each side gains, what the marriage means, the cost and Send Proposal.
//
// The model: a stop for the two, and whoever decides for the other (each the person with "Spouse" after how they relate to you, their realm's coat of
// arms; an empty side "Spouse, No Character"), a stop for the list (the check boxes, then the table,
// character_table.h), and once someone is picked a stop for the offer, focus going to it (and to the list when the
// pick is cleared).
#include <memory>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/character_table.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "game/gui.h"
#include "game/scan.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

class MarriageScreen : public ModelledScreen {
 public:
  MarriageScreen()
      : ModelledScreen("marriage", "middle", "marriage_interaction_window"), rows_(*this, "mi:"), table_(*this) {
    known_by({"CMarriageInteractionWindow"});
  }

  void on_update() override { table_.update(); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget header = essential(window, "header");
    const Widget left = essential(window, "left_main_portrait");
    if (!header || !left) return;
    rows_.begin(surface, current_frame());
    const Widget list = part(window, "character_list");
    const Widget offer = part(window, "marriage_info_and_send_offer");
    const Widget sides = game::parent(game::parent(left));   // the two sides and Clear Character

    b.begin_stop("people");
    rows_.add_part(b, header);
    b.note_reference(header);
    // each side (the one married off, their spouse, and the recipient or actor when another decides for them): a box
    // of the portrait's box and its caption
    for (Widget k : game::shown_children(sides)) {
      Widget portrait_box = nullptr;
      for (Widget c : game::shown_children(k))
        if (!portrait_box && !game::portraits_under(c).empty()) portrait_box = c;
      if (portrait_box && !game::is_text(k)) side(b, k, portrait_box);
      else rows_.add_part(b, k);
    }

    // the rest of the window's column: the list or the offer, and what a mod adds
    const bool picked = offer != nullptr;
    for (Widget k : game::shown_children(game::parent(sides))) {
      if (k == sides || game::is_under(header, k)) continue;
      if (list && (k == list || game::is_under(list, k))) {
        b.begin_stop("list");
        list_rows(b, list);
      } else if (offer && (k == offer || game::is_under(offer, k))) {
        b.begin_stop("offer");
        rows_.add_part(b, k);
      } else {
        rows_.add_part(b, k);
      }
    }
    if (picked && !was_picked_) focus_stop(core::Key("offer"));
    else if (!picked && was_picked_ && list) {
      if (const auto first = table_.first_row()) focus_row(*first);   // the candidates again
      else focus_stop(core::Key("list"));
    }
    was_picked_ = picked;
  }

 private:
  // One side: the person, "Spouse" after how they relate to you, their realm's coat of arms; an empty side its
  // caption and the empty portrait's words ("Spouse, No Character"), Enter the portrait.
  void side(core::GraphBuilder& b, Widget box, Widget portrait_box) {
    std::string caption;
    for (Widget t : game::texts_under(box))
      if (!game::is_under(t, portrait_box)) {
        caption = said(t);
        b.note_reference(t);
      }
    const std::vector<Widget> people = game::portraits_under(portrait_box);
    if (people.empty()) { rows_.add_part(b, box); return; }
    const Widget portrait = people.front();
    if (!rows_.add_card(b, portrait, box, caption)) {
      const std::string nobody = rows_.nodes().label(rows_.item_of(portrait), rows_.frame());
      rows_.add(b, rows_.item_of(portrait), caption.empty() ? nobody : nobody.empty() ? caption : caption + ", " + nobody);
      for (Widget k : game::all_where(portrait_box, game::is_button)) b.note_reference(k);   // the silhouette's glow
      rows_.add_part(b, box);
    }
  }

  // The list's part: the check boxes and the prompt as the window's rows, the candidates as a table.
  void list_rows(core::GraphBuilder& b, Widget list) {
    const std::vector<CharacterTable::Found> lists = CharacterTable::find(list);
    for (Widget k : game::shown_children(list)) {
      const CharacterTable::Found* found = nullptr;
      for (const CharacterTable::Found& f : lists)
        if ((f.area ? f.area : f.grid) == k || game::is_under(f.area ? f.area : f.grid, k)) found = &f;
      if (found) table_.emit(b, rows_.surface(), *found, "mi:list", {}, &parts());
      else rows_.add_part(b, k);
    }
  }

  WindowRows rows_;
  CharacterTable table_;
  bool was_picked_ = false;
};

}  // namespace

void register_marriage(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<MarriageScreen>());
}

}  // namespace ck3::app
