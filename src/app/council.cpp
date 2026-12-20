// The Council window (`council_window` in `windows_layer`, game/gui/window_council.gui; F4). Known by its view,
// CCouncilWindow. build/research/realm_council_court.md (2) has the file read whole.
//
// From the picture (2026-12-20, the walk save's petty king): "Council" over six cards in three rows of two (the
// spouse's or vizier's seat and the chaplain's, then the chancellor and the steward, then the marshal and the
// spymaster). A card: the councillor's portrait with their opinion, the position's name and their first name, the
// position's skill (an icon and a number), a button to appoint another, and the tasks the position can be given, as
// icons, the chosen one pressed in. A vassal sees tabs over the cards (their own council, their liege's).
//
// The model, one stop: the window's column in its order; each card a region whose first row is the position's name
// (its description on Space), then the councillor (name, age, relation, opinion), their skill named
// ("Diplomacy 17"), then the rest of the card as it is: the appoint button, the tasks ("selected" on the chosen
// one), the task's progress. The cards have no names of their own: a card is the box around a `title` text that
// holds no other title.
#include <memory>
#include <string>
#include <vector>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/game_text.h"
#include "core/graph_builder.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

class CouncilScreen : public ModelledScreen {
 public:
  CouncilScreen() : ModelledScreen("council", "windows_layer", "council_window") { known_by({"CCouncilWindow"}); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    // your council; a vassal's liege's council is the same layout in `council_refresh`
    if (!essential(window, "my_council")) return;
    cards_.clear();
    const auto is_title = [](Widget w) { return game::is_text(w) && game::name(w) == "title"; };
    const std::vector<Widget> titles = game::every_where(window, is_title);
    for (Widget t : titles) {
      // the card: the largest box around the title that holds no other title (the portrait is beside the rest)
      Widget card = game::parent(t);
      while (card && game::parent(card) && game::parent(card) != window &&
             game::every_where(game::parent(card), is_title).size() == 1)
        card = game::parent(card);
      if (card && card != window) cards_.push_back({card, t});
    }
    b.begin_stop("council");
    read(b, window);
  }

 private:
  struct Card { Widget box, title; };

  const Card* card_of(Widget w) const {
    for (const Card& c : cards_) if (c.box == w) return &c;
    return nullptr;
  }
  bool holds_card(Widget w) const {
    for (const Card& c : cards_) if (game::is_under(c.box, w)) return true;
    return false;
  }

  void read(core::GraphBuilder& b, Widget part) {
    for (Widget k : game::shown_children(part)) {
      // the title and Close
      if (game::name(k) == "header" || game::name(k) == "header_text") { b.note_reference(k); continue; }
      if (const Card* c = card_of(k)) card(b, *c);
      else if (holds_card(k) || Parts::optional(k, "header_text")) read(b, k);
      else rows_.add_part(b, k);
    }
  }

  void card(core::GraphBuilder& b, const Card& c) {
    b.set_region(core::Key("cn:" + game::path(rows_.surface().widget, c.box)));
    // the position, with its description
    if (!said(c.title).empty()) rows_.add(b, rows_.item_of(c.title), said(c.title));
    else b.note_reference(c.title);
    // the councillor, with their opinion of you (printed beside the portrait, not around it)
    const std::vector<Widget> people = game::portraits_under(c.box);
    if (!people.empty()) {
      const Widget opinion =
          game::first_where(c.box, [](Widget w) { return game::is_text(w) && core::is_opinion(said(w)); });
      if (rows_.add_person(b, people.front(), c.box, {}, opinion ? game::parent(opinion) : nullptr)) {
        if (opinion) b.note_reference(opinion);
        // their first name, printed under the position: the person's row says it
        bool after = false;
        for (Widget k : game::shown_children(game::parent(c.title))) {
          if (k == c.title) { after = true; continue; }
          if (after && game::is_text(k)) { b.note_reference(k); break; }
        }
      }
    }
    skill(b, c.box);
    rows_.add_part(b, c.box);
    b.set_region(core::Key());
  }

  // The position's skill: a number beside the skill's icon, named by the icon's frame (icon_skills.dds, in the
  // game's order: gui/texticons.gui's `skill_*_icon` take its sixths in this order).
  void skill(core::GraphBuilder& b, Widget box) {
    const Widget value = Parts::optional(box, "skill_value");   // a position with no main skill (the spouse) has none
    if (!value || game::hidden(value)) return;
    static const char* const kSkills[] = {"diplomacy", "martial", "stewardship", "intrigue", "learning"};
    std::string name;
    if (const Widget icon = Parts::optional(game::parent(value), "skill_icon"))
      if (const std::optional<int> f = game::frame(icon); f && *f >= 1 && *f <= 5)
        name = game::localize(std::string("game_concept_") + kSkills[*f - 1]);
    RowExtras extras;
    extras.tooltip_from = game::parent(value);   // the skill's effects
    rows_.add(b, rows_.item_of(value), name.empty() ? said(value) : name + " " + said(value), extras);
  }

  std::vector<Card> cards_;
  WindowRows rows_{*this, "cn:"};
};

}  // namespace

void register_council(core::ScreenManager& screens) { screens.register_screen(std::make_unique<CouncilScreen>()); }

}  // namespace ck3::app
