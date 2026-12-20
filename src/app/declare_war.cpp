// The window for declaring a war (`declare_war_window` in `middle`, game/gui/interaction_declare_war.gui; the
// Declare War interaction). Known by its view, CDeclareWarInteractionWindow. build/research/interactions.md (3) has
// the file read whole.
//
// From the picture (2026-12-20, the walk save, on Earl Muiredach of Desmond): the two sides drawn over each other:
// the player and the enemy (portrait, realm, Allies (N)), their soldiers and gold, and which is stronger; then the
// casus belli to choose from (each a button with its words; once one is chosen, it alone, and a click puts the list
// back); once one is chosen, the objective, the outcome tabs and what victory, white peace or defeat brings, the
// options; warnings, the defender's allies, the cost, Declare War and Automated Armies.
//
// The model: three stops, as the window's rows read them (window_rows.h: a person with their opinion, a number
// named by its box's tooltip): the sides (the people first, then the numbers and the comparison), the casus belli
// (what is between the sides and the warnings: the list, or the chosen one and the war it makes), and the
// declaring (warnings, cost, Declare War).
#include <memory>
#include <string>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"

namespace ck3::app {
namespace {

using game::Widget;

class DeclareWarScreen : public ModelledScreen {
 public:
  DeclareWarScreen() : ModelledScreen("declare_war", "middle", "declare_war_window") {
    known_by({"CDeclareWarInteractionWindow"});
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    characters_ = essential(window, "layer_two_characters");
    war_ = essential(window, "layer_one_war");
    warnings_ = part(window, "additional_warning_box");
    if (!characters_ || !war_) return;
    stage_ = Stage::sides;
    sides_read_ = false;
    b.begin_stop("sides");
    read(b, window);
  }

 private:
  enum class Stage { sides, casus_belli, declare };

  void read(core::GraphBuilder& b, Widget box) {
    for (Widget k : game::shown_children(box)) {
      const bool has_sides = game::is_under(characters_, k) || game::is_under(war_, k);
      if (has_sides && stage_ == Stage::sides && (k == characters_ || k == war_)) {
        if (sides_read_) continue;
        // the people first: the comparison says what the numbers mean between them
        // each side apart (a person's row is the largest box around the portrait holding no other, which would be
        // the whole side: realm, Allies), with its numbers from the other layer
        struct Side { const char* box; const char* army; const char* gold; };
        for (const Side side_names : {Side{"player_character", "your_army", "your_gold"},
                                      Side{"enemy_character", "enemy_army", "enemy_gold"}}) {
          const Widget side = part(characters_, side_names.box);
          if (!side) continue;
          const std::vector<Widget> portraits = game::portraits_under(side);
          if (portraits.size() == 1) {
            // the person (their box is the picture's: their realm's coat of arms on it is read next, by itself)
            rows_.add_person(b, portraits[0], game::parent(portraits[0]));
            if (const Widget coat = game::first_where(side, [](Widget w) { return game::is_coat_of_arms(w); }))
              rows_.add_tip(b, coat);
          }
          rows_.add_part(b, side);   // Allies (N)
          // their soldiers and gold, by the icons' concepts ("Soldiers, 684")
          for (const char* name : {side_names.army, side_names.gold})
            if (const Widget box = part(war_, name)) {
              rows_.add_resource(b, box);
              b.note_reference(box);
            }
        }
        rows_.add_part(b, characters_);   // anything else on that layer
        rows_.add_part(b, war_);
        sides_read_ = true;
        continue;
      }
      if (has_sides || (warnings_ && warnings_ != k && game::is_under(warnings_, k))) {
        read(b, k);
        continue;
      }
      if (k == warnings_) {
        stage_ = Stage::declare;
        b.begin_stop("declare");
      } else if (stage_ == Stage::sides && sides_read_) {
        stage_ = Stage::casus_belli;
        b.begin_stop("casus_belli");
      }
      rows_.add_part(b, k);
    }
  }

  Widget characters_ = nullptr, war_ = nullptr, warnings_ = nullptr;
  Stage stage_ = Stage::sides;
  bool sides_read_ = false;
  WindowRows rows_{*this, "dw:"};
};

}  // namespace

void register_declare_war(core::ScreenManager& screens) { screens.register_screen(std::make_unique<DeclareWarScreen>()); }

}  // namespace ck3::app
