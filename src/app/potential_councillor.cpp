// The window for choosing who holds a council seat (`potential_councillor_window` in `middle`,
// game/gui/window_council_potential_councillor.gui; Enter on a seat of the Council window, F4). The game builds it
// inside the Council window's object (CCouncilWindow +0xe8, a CPotentialCouncillorWindow), so it is known by the
// id "potential_councillor" (game/views.cpp).
//
// From the picture (2026-12-20, the walk save's Chancellor): the header ("Appoint a Chancellor", Close); the one
// holding the seat ("Currently Appointed Councillor"): a portrait with their opinion of you, their name, how they
// relate to you, Fire, and "Skills" with five numbers; then the candidates, the shared list of characters (Filters,
// "Sort by:", the order, the skills' sort buttons, the list), each entry with its own button beside it: Assign, Swap
// (one on the council already), Reassign, or Recruit (a guest).
//
// The model: two stops. The seat: the councillor as a person, Fire, their skills named ("Skills, Diplomacy 17,
// ..."). The candidates: the character table (character_table.h), whose last column is each entry's own button.
// Focus starts on the candidates.
#include <memory>
#include <string>

#include "app/character_table.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "core/message_builder.h"

namespace ck3::app {
namespace {

using game::Widget;

class PotentialCouncillorScreen : public ModelledScreen {
 public:
  PotentialCouncillorScreen() : ModelledScreen("potential_councillor", "middle", "potential_councillor_window") {
    known_by({"potential_councillor"});
  }
  core::Key initial_focus_stop() const override { return core::Key("candidates"); }
  void on_update() override { table_.update(); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    const Widget list = essential(window, "character_list");
    if (!list || !essential(list, "characters_grid")) return;
    const std::vector<CharacterTable::Found> lists = CharacterTable::find(list);
    if (lists.empty()) return;
    // the box that holds the list among the window's boxes, and the seat's box before it
    Widget list_box = list;
    while (game::parent(list_box) && game::parent(list_box) != window && game::parent(game::parent(list_box)) != window)
      list_box = game::parent(list_box);

    b.begin_stop("seat");
    for (Widget k : game::shown_children(game::parent(list_box))) {
      if (k == list_box) continue;
      if (game::is_under(list, k)) continue;
      seat(b, k);
    }
    b.begin_stop("candidates");
    table_.emit(b, surface, lists.front(), "pc:list", {}, &parts());
    rows_.add_part(b, list_box);   // anything else in the list's box (a mod's)
  }

 private:
  // The seat's box: the councillor as a person (the texts beside the portrait are their row's: "Currently
  // Appointed Councillor" its heading, then their name and relation), then the rest (Fire), then their skills as one
  // row (their caption, then each skill named).
  void seat(core::GraphBuilder& b, Widget box) {
    const std::vector<Widget> portraits = game::portraits_under(box);
    std::string heading;
    if (portraits.size() == 1) {
      const Widget portrait = portraits.front();
      const Widget own = game::parent(portrait);   // the portrait's box, with their opinion
      // the column of texts beside it: the first box after the portrait's that starts with a text
      Widget column = nullptr;
      bool after = false;
      for (Widget k : game::shown_children(game::parent(own))) {
        if (k == own) { after = true; continue; }
        const std::vector<Widget> texts = game::texts_under(k);
        if (after && !texts.empty() && !game::is_button(k)) { column = k; break; }
      }
      if (column) {
        bool first = true;
        for (Widget k : game::shown_children(column)) {
          if (!game::is_text(k)) continue;
          if (first) heading = game::speakable(game::raw_text(k));
          first = false;
          b.note_reference(k);
        }
      }
      if (!heading.empty()) b.push_context(heading);
      rows_.add_person(b, portrait, own);
      if (column) rows_.add_part(b, column);   // Fire
    }
    skills_row(b, box);
    rows_.add_part(b, box);   // what is left (an empty seat's words, a mod's)
    if (!heading.empty()) b.pop_context();
  }

  void skills_row(core::GraphBuilder& b, Widget box) {
    if (const Widget skills = Parts::optional(box, "skills_grid")) {   // an empty seat has no skills
      Widget caption = nullptr;
      for (Widget t : game::texts_under(game::parent(skills)))
        if (!game::is_under(t, skills)) { caption = t; break; }
      core::MessageBuilder m;
      if (caption) m.list_item().fragment(game::speakable(game::raw_text(caption)));
      skill_fragments(m, skills);
      if (caption) rows_.add(b, rows_.item_of(caption), m.build());
      b.note_reference(skills);
    }
  }

  WindowRows rows_{*this, "pc:"};
  CharacterTable table_{*this};
};

}  // namespace

void register_potential_councillor(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<PotentialCouncillorScreen>());
}

}  // namespace ck3::app
