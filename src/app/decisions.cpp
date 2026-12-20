// The Decisions window (`decisions_view` in `windows_layer`, game/gui/window_decisions.gui; F9) and the window of one
// decision it opens (`decisiondetail_view` in `middle`, window_decisions_detail.gui). Known by their views,
// CDecisionsView and CDecisionDetailView. build/research/decisions.md has both files read whole.
//
// From the picture (2026-12-20, the walk save): "Decisions" over the window; two tabs, Decisions and Great Projects
// (the tabs only when the player has a great project to see); the groups one under the other, "Major Decisions (3)",
// "Realm Decisions (5)", each over its decisions, a picture and a name each, the ones the player cannot take grey with
// a cross. The detail: the decision's name, a picture, its description, "Effects" over the effects, "Requirements"
// over them (each line marked met or not by an icon), the cost, the button that takes it ("Summon the priest"), and
// "Notify when this Decision becomes available".
//
// The list:
//  - the tabs, when shown;
//  - the decisions, flat: each group's name a context and a region over its decisions (`Ctrl+Up`/`Ctrl+Down` between
//    groups; the user's rule for small groups, 2026-11-18), each decision by its name, then its tooltip (why not, what
//    it does). Enter opens its window. A group's list builds only the decisions in view (a fixedgridbox): the model
//    has it build them all (game::build_whole), so every decision is a row, and type-ahead finds any of them;
//  - the great projects, as the fallback reads them.
// The detail: its description, effects and requirements first (each heading a context), what the decision asks to
// choose (when it does), then the cost, the buttons and the notify check box.
#include <memory>
#include <string>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"

namespace ck3::app {
namespace {

using game::Widget;

// The first words of a box (a group's name on its button; a heading over a text).
std::string first_words(Widget under, Widget* which = nullptr) {
  for (Widget t : game::texts_under(under)) {
    std::string said = game::speakable(game::raw_text(t));
    if (said.empty()) continue;
    if (which) *which = t;
    return said;
  }
  return {};
}

class DecisionsScreen : public ModelledScreen {
 public:
  DecisionsScreen() : ModelledScreen("decisions", "windows_layer", "decisions_view") { known_by({"CDecisionsView"}); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    // the tabs: only with a great project to see
    if (const Widget tabs = Parts::optional(window, "decision_tabs")) {   // only with great projects
      b.begin_stop("tabs");
      rows_.add_part(b, tabs);
    }
    const Widget groups = essential(window, "decision_groups_container");
    parts().expect(window, "decisions_in_group");
    if (groups && !game::hidden(groups)) {
      b.begin_stop("decisions");
      for (Widget group : game::shown_children(groups)) {
        // its name is on the button that folds it ("Major Decisions (3)"); its decisions in a grid under it
        const Widget fold = game::first_where(group, [](Widget w) { return game::is_button(w); });
        const Widget grid = Parts::optional(group, "decisions_in_group");   // expected of the window above
        const std::string name = fold ? first_words(fold) : std::string();
        if (!grid || game::hidden(grid)) {
          // folded (the game unfolds a group whenever it builds it; a click folds it): the button, to unfold it
          if (fold) rows_.add(b, rows_.item_of(fold), name);
          continue;
        }
        if (fold) b.note_reference(fold);
        game::build_whole(grid);
        const bool headed = !name.empty();
        if (headed) {
          b.set_region(core::Key("dc:group:" + game::path(window, group)));
          b.push_context(name);
        }
        rows_.add_part(b, grid);
        if (headed) b.pop_context();
      }
      b.set_region(core::Key());
    }
    if (const Widget projects = part(window, "tab_projects"); projects && !game::hidden(projects)) {
      b.begin_stop("projects");
      rows_.add_headed_part(b, projects);
    }
  }

 private:
  WindowRows rows_{*this, "dc:"};
};

class DecisionDetailScreen : public ModelledScreen {
 public:
  DecisionDetailScreen() : ModelledScreen("decision_detail", "middle", "decisiondetail_view") {
    known_by({"CDecisionDetailView"});
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    // what the decision is: its description, effects and requirements (the first step; a decision with a second
    // step hides them for its choice)
    b.begin_stop("about");
    if (const Widget description = part(window, "description"); description && !game::hidden(description))
      rows_.add_part(b, description);
    headed(b, window, part(window, "effect"));
    headed(b, window, part(window, "requirements"));
    if (const Widget extra = part(window, "additional_widgets_desc_container")) rows_.add_part(b, extra);
    // what it asks to choose (a dropdown of options, a character, a holy site...; one of the decision's own widgets)
    if (const Widget choice = part(window, "custom_widgets_container"); choice && !game::hidden(choice)) {
      b.begin_stop("choice");
      rows_.add_part(b, choice);
    }
    // the rest: the cost, the assembly's approval, Back or Next, the button that takes it, Notify
    b.begin_stop("actions");
    if (const Widget header = part(window, "header")) b.note_reference(header);   // the title and Close (ModelledScreen)
    rows_.add_part(b, window);
  }

 private:
  // A box with a heading over its text ("Effects", "Requirements"): the heading a context and a region.
  void headed(core::GraphBuilder& b, Widget window, Widget box) {
    if (!box || game::hidden(box)) return;
    Widget heading = nullptr;
    const std::string name = first_words(box, &heading);
    if (heading) b.note_reference(heading);
    if (!name.empty()) {
      b.set_region(core::Key("dd:" + game::path(window, box)));
      b.push_context(name);
    }
    rows_.add_part(b, box);
    if (!name.empty()) b.pop_context();
    b.set_region(core::Key());
  }

  WindowRows rows_{*this, "dd:"};
};

}  // namespace

void register_decisions(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<DecisionsScreen>());
  screens.register_screen(std::make_unique<DecisionDetailScreen>());
}

}  // namespace ck3::app
