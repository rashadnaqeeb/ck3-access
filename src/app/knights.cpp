// The Knights window (`knight_view` in `middle`, game/gui/window_knights.gui; Knights and Accolades in the Military
// window, CKnightsView).
//
// From the picture: the header "Knights and Accolades"; "Accolades: 0/1" over a row of accolade slots (an acclaimed
// knight's portrait, Create Accolade, or a locked slot, each named only by its tooltip); "Knights: 4/4" and "Knight
// Effectiveness: 100%"; Invite Knights (a decision) and Permissions; then "Eligible Courtiers and Vassals" with their
// count over a list, a card a person: their portrait (their title's coat of arms on it, their opinion), their name
// and relation, their prowess, and Force, Allow and Forbid (the one in force pressed in), or Recruit to Court for a
// guest. Permissions opens a panel beside the window (`knight_permissions`): minimum prowess, which family, court
// and vassals may serve, by check boxes and dropdowns.
//
// The model: a stop for the window's head (read by the tree reader), a stop for the list (the heading and its count
// as its context; each person a region, Ctrl+Up and Ctrl+Down between them: the person's row, the coat of arms,
// prowess, their buttons), and, while the panel shows, a stop for it, where focus goes when it opens. The list is a
// fixedgridbox built whole.
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "core/game_text.h"
#include "game/gui.h"
#include "core/loc.h"
#include "game/scan.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

class KnightsScreen : public ModelledScreen {
 public:
  KnightsScreen() : ModelledScreen("knights", "middle", "knight_view"), rows_(*this, "kn:"), reader_(rows_, "kn:") {
    known_by({"CKnightsView"});
  }

 protected:
  // where focus was while the panel was closed (asked between renders: during one the navigator has no row)
  void on_update() override {
    if (!was_open_) back_ = focused_row();
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget list = essential(window, "knights");   // the scroll area of the list: the window's main box
    if (!list) return;
    rows_.begin(surface, current_frame());
    reader_.begin();
    const Widget grid = game::first_where(list, [](Widget w) { return game::is_grid(w); });
    if (grid) game::build_whole(grid);
    const Widget panel = part(window, "knight_permissions");
    const bool open = panel != nullptr;   // shown only while Permissions is pressed in

    b.begin_stop("knights");
    if (const Widget header = part(window, "header")) {
      rows_.add_part(b, header);
      b.note_reference(header);
    }
    // the panel and the list are read in stops of their own
    if (panel) b.note_reference(panel);
    b.note_reference(list);
    // the list's heading and count: the box before the list, its words the list's context
    std::string context;
    for (Widget w : heading_parts(list)) {
      b.note_reference(w);
      for (Widget t : game::every_where(w, [](Widget x) { return game::is_text(x); }))
        if (const std::string s = said(t); !s.empty())
          context += (context.empty() ? std::string() : loc::current().punctuation().list) + s;
    }
    for (Widget k : game::shown_children(window)) reader_.read(b, k);
    reader_.finish(b);

    b.begin_stop("list");
    if (!context.empty()) b.push_context(context);
    if (grid)
      for (Widget entry : game::shown_children(grid)) card(b, entry);
    rows_.add_part(b, list);   // what the cards did not take
    if (!context.empty()) b.pop_context();

    if (open) {
      b.begin_stop("permissions");
      permissions(b, panel);
      if (!was_open_) {
        focus_stop(core::Key("permissions"));
      }
    } else if (was_open_) {
      // the panel closed (its Close, or Permissions again): back where it was opened from
      if (back_) focus_row(*back_);
      else focus_stop(core::Key("knights"));
    }
    was_open_ = open;
  }

 private:
  // The words just before the list, in the box before it beside Permissions: its last text directly in it and what
  // follows ("Eligible Courtiers and Vassals", then a box with the count "15").
  static std::vector<Widget> heading_parts(Widget list) {
    std::vector<Widget> out;
    const Widget parent = game::parent(list);
    if (!parent) return out;
    Widget before = nullptr;
    for (Widget k : game::shown_children(parent)) {
      if (k == list) break;
      before = k;
    }
    if (!before) return out;
    for (Widget k : game::shown_children(before)) {
      if (game::is_text(k)) out.clear();
      if (game::is_text(k) || !out.empty()) out.push_back(k);
    }
    return out;
  }

  // The panel: its header, then its rows down the scrolled column as the window's rows read them (a caption names
  // its dropdown and its check box), where a box whose only words are one text and
  // that holds no control heads the rows after it ("Family and Relations", "Court", "Traits": a context and a
  // region); then what is under the column (Other restrictions apply, Reset to Defaults).
  void permissions(core::GraphBuilder& b, Widget panel) {
    b.set_region(core::Key("kn:perm:top"));   // Ctrl+Down from the top rows reaches the first heading
    if (const Widget header = part(panel, "header")) {
      rows_.add_part(b, header);
      b.note_reference(header);
    }
    const Widget scroll = game::first_where(panel, [](Widget w) { return game::class_name(w) == "CPdxGuiScrollArea"; });
    const std::vector<Widget> column = scroll ? game::shown_children(scroll) : std::vector<Widget>();
    bool headed = false;
    if (column.size() == 1)
      for (Widget k : game::shown_children(column.front())) {
        const std::vector<Widget> texts = game::texts_under(k);
        const bool heading = !game::is_text(k) && texts.size() == 1 && !said(texts.front()).empty() &&
                             !game::first_where(k, [](Widget w) { return game::is_button(w) || game::is_dropdown(w); });
        if (heading) {
          if (headed) b.pop_context();
          b.set_region(core::Key("kn:perm:" + game::path(rows_.surface().widget, k)));
          b.push_context(said(texts.front()));
          b.note_reference(k);
          headed = true;
          continue;
        }
        rows_.add_part(b, k);
      }
    if (headed) {
      b.pop_context();
      b.set_region(core::Key("kn:perm:after"));
    }
    rows_.add_part(b, panel);
  }

  // A person: a region of their own, their row first (name, age, relation, opinion), their title's coat of arms,
  // then the rest of the card (prowess, Force, Allow, Forbid or Recruit to Court).
  void card(core::GraphBuilder& b, Widget entry) {
    const std::vector<Widget> people = game::portraits_under(entry);
    if (people.empty()) { rows_.add_part(b, entry); return; }
    const Widget portrait = people.front();
    b.set_region(core::Key("kn:card:" + game::path(rows_.surface().widget, entry)));
    rows_.add_person(b, portrait, game::parent(portrait));
    for (Widget coat : game::all_where(entry, [](Widget w) { return game::is_coat_of_arms(w); }))
      if (!game::is_under(coat, portrait)) rows_.add_tip(b, coat);
    // the name and relation printed on the card (the box of the first words outside the portrait): the person's row
    // says them
    for (Widget t : game::texts_under(entry)) {
      if (game::is_under(t, game::parent(portrait)) || core::is_number(said(t)) || core::is_opinion(said(t))) continue;
      b.note_reference(game::parent(t));
      break;
    }
    rows_.add_part(b, entry);
    b.set_region(core::Key());
  }

  WindowRows rows_;
  TreeReader reader_;
  bool was_open_ = false;
  std::optional<core::ControlId> back_;   // the row focus was on when the panel opened
};

}  // namespace

void register_knights(core::ScreenManager& screens) { screens.register_screen(std::make_unique<KnightsScreen>()); }

}  // namespace ck3::app
