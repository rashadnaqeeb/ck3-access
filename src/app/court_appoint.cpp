// The window for appointing someone to a court position (`appoint_court_position_view` in `middle`,
// game/gui/window_court_positions.gui; Enter on an empty position in the Court window). Known by its view,
// CCourtPositionAppointView.
//
// From the picture (2026-12-20, the walk save's Personal Physician): the header ("Appoint Personal Physician",
// Close); the position's name, salary and description; Filters, "Sort by:" and the order; the candidates, each a
// portrait with their opinion of you beside a button with their name, age, relation, personality, aptitude and five
// skill numbers (the button picks them, and stays pressed in); the count ("15 of 15 Characters"); then what the
// picked one would do (or "Select a character to fill the role"), Appoint and Toggle Automation.
//
// The model: three stops, as the window's rows read them: the position, the candidates (the list's controls, then a
// row for each: "Lorcán ua Ceannéidigh, 37, Your Courtier, Insane Lackey, Aptitude: Poor, Diplomacy 14, ..., +21",
// pressed in when picked, Enter picks, Space the person's tooltip), and the appointing (what follows the list).
#include <memory>
#include <string>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/game_text.h"
#include "core/graph_builder.h"
#include "core/message_builder.h"
#include "game/text.h"

namespace ck3::app {
namespace {

using game::Widget;

class CourtAppointScreen : public ModelledScreen {
 public:
  CourtAppointScreen() : ModelledScreen("court_appoint", "middle", "appoint_court_position_view") {
    known_by({"CCourtPositionAppointView"});
  }
  // Opened to pick someone: focus starts on the candidates.
  core::Key initial_focus_stop() const override { return core::Key("candidates"); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    const Widget list = essential(window, "character_list");
    const Widget grid = list ? essential(list, "characters_grid") : nullptr;
    if (!grid) return;
    // the box that holds the list, and the box of the position's words before it
    Widget list_box = list;
    while (game::parent(list_box) && game::parent(list_box) != window && game::parent(game::parent(list_box)) != window)
      list_box = game::parent(list_box);

    bool past_list = false;
    b.begin_stop("position");
    for (Widget k : game::shown_children(game::parent(list_box))) {
      if (k == list_box) {
        b.begin_stop("candidates");
        candidates(b, list, grid);
        past_list = true;
        b.begin_stop("appoint");
        continue;
      }
      rows_.add_part(b, k);
    }
    if (!past_list) rows_.add_part(b, list);
  }

 private:
  static std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

  void candidates(core::GraphBuilder& b, Widget list, Widget grid) {
    // the list's controls (filters, sort), then each candidate, then the rest (the count)
    for (Widget k : game::shown_children(list)) {
      if (game::is_under(grid, k)) break;
      rows_.add_part(b, k);
    }
    for (Widget entry : game::shown_children(grid)) candidate(b, entry);
    b.note_reference(grid);
    rows_.add_part(b, list);
  }

  void candidate(core::GraphBuilder& b, Widget entry) {
    const std::vector<Widget> portraits = game::portraits_under(entry);
    const Widget button = game::first_where(entry, [&portraits](Widget w) {
      return game::is_button(w) && !game::texts_under(w).empty() &&
             (portraits.empty() || !game::is_under(w, portraits.front()));
    });
    if (!button) { rows_.add_part(b, entry); return; }
    const Widget skills = Parts::optional(button, "skills_grid");   // a mod's entry may have none
    core::MessageBuilder m;
    for (Widget t : game::texts_under(button)) {
      if (skills && game::is_under(t, skills)) continue;
      std::string s = said(t);
      // the relation is printed after a bar ("|  Your Courtier")
      while (!s.empty() && (s.front() == '|' || s.front() == ' ')) s.erase(0, 1);
      if (!s.empty()) m.list_item().fragment(s);
    }
    if (skills) {
      static const char* const kSkills[] = {"diplomacy", "martial", "stewardship", "intrigue", "learning"};
      const std::vector<Widget> values = game::texts_under(skills);
      for (std::size_t i = 0; i < values.size(); i++) {
        const std::string name = i < 5 ? game::localize(std::string("game_concept_") + kSkills[i]) : std::string();
        m.list_item().fragment(name.empty() ? said(values[i]) : name + " " + said(values[i]));
      }
    }
    // their opinion of you, printed beside the portrait
    for (Widget t : game::texts_under(entry))
      if (!game::is_under(t, button) && core::is_opinion(said(t))) { m.list_item().fragment(said(t)); break; }
    RowExtras extras;
    if (!portraits.empty()) extras.tooltip_from = portraits.front();
    rows_.add(b, rows_.item_of(button), m.build(), extras);
    b.note_reference(entry);
  }

  WindowRows rows_{*this, "ca:"};
};

}  // namespace

void register_court_appoint(core::ScreenManager& screens) { screens.register_screen(std::make_unique<CourtAppointScreen>()); }

}  // namespace ck3::app
