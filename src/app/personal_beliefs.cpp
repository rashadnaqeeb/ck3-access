// Personal Beliefs (`window_personal_beliefs` in `middle`, game/gui/window_personal_beliefs.gui; the hub's
// fulfillment button, CPersonalBeliefsWindow).
//
// From the picture: the header; on the left the rite and faith followed ("You follow Insularism", "Part of the
// Catholic Faith"), "Your Personal Tenets" with the slots used ("(1/1)", its tooltip the slots' sources), each slot's
// tenet (a banner with its popularity, the name, what it does, Reject and Swap) or Add for an empty one, then the
// fulfillment ("Spiritual Fulfillment: 20", "You are: Penitent") over a bar marked with each level's threshold. On
// the right the tabs (Tenets, Doctrines), or while a tenet is being added or swapped a heading with Cancel; the sort;
// then the tenets in foldout groups ("Known Tenets"), each a banner with its popularity and the fulfillment it gives,
// its name and what it does, a button over the whole entry picking it while one is picked. Doctrines: the rite's
// doctrines by category, as the faith window shows them.
//
// The model: a stop for the left side, a stop for the right. A tenet is one row: its name, the fulfillment it gives
// ("Spiritual Fulfillment +10", the game's concept and number), its popularity (its badge's tooltip line), then what
// it does; Space its tooltip, Enter picks it while picking. A group of tenets is a region headed by its foldout. The
// bar's thresholds are left out (the level is said; its tooltip has the rest).
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/game_text.h"
#include "core/graph_builder.h"
#include "game/gui.h"
#include "game/scan.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

// A tenet's pieces: its box (the banner's column beside the column of its name and what it does).
struct Tenet {
  Widget box = nullptr;      // the hbox holding the two columns (and a slot's Reject and Swap)
  Widget banner = nullptr;   // the banner: its button, the popularity badge, the fulfillment it gives
  Widget words = nullptr;    // the column of the name and what it does
};

// The banner: a button with no words of its own in a box with texts (the popularity badge, the fulfillment), alone
// in a column, beside a column whose first two texts are the tenet's name and what it does (at most a third: not a
// list; none of them in a button: not a foldout over a list).
bool tenet_of(Widget button, Tenet* out) {
  if (!game::is_button(button) || !game::texts_under(button).empty()) return false;
  const Widget banner = game::parent(button);
  if (!banner || game::is_button(banner) || game::texts_under(banner).empty()) return false;
  const Widget column = game::parent(banner);
  const Widget box = column && !game::is_button(column) ? game::parent(column) : nullptr;
  if (!box || game::is_button(box)) return false;
  const std::vector<Widget> kids = game::shown_children(box);
  for (std::size_t i = 0; i + 1 < kids.size(); ++i) {
    if (kids[i] != column) continue;
    for (std::size_t j = i + 1; j < kids.size(); ++j) {
      const std::size_t texts = game::texts_under(kids[j]).size();
      if (texts >= 2 && texts <= 3 && game::all_where(kids[j], game::is_button).empty()) {
        *out = {box, banner, kids[j]};
        return true;
      }
    }
  }
  return false;
}

bool has_button(Widget w) { return game::first_where(w, [](Widget k) { return game::is_button(k); }) != nullptr; }

// A doctrine on the Doctrines tab: its name beside a box with its state ("Equal" and "Known"; "Male Dominated" and
// "Main Doctrine"), nothing to press.
bool is_doctrine(Widget w) {
  if (game::is_text(w) || has_button(w)) return false;
  const std::vector<Widget> texts = game::texts_under(w);
  return texts.size() == 2 && game::parent(texts[0]) == w && game::parent(texts[1]) != w;
}

class PersonalBeliefsScreen : public ModelledScreen {
 public:
  PersonalBeliefsScreen()
      : ModelledScreen("personal_beliefs", "middle", "window_personal_beliefs"), rows_(*this, "pb:") {
    known_by({"CPersonalBeliefsWindow"});
  }

 protected:
  void on_update() override {
    if (!was_picking_) back_ = focused_row();
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget slots = essential(window, "personal_tenets_tutorial_uses_this");
    const Widget right = essential(window, "personal_beliefs_right_side_tutorial_uses_this");
    if (!slots || !right) return;
    rows_.begin(surface, current_frame());
    const Widget header = part(window, "header");
    const Widget fulfillment = part(window, "spiritual_fulfillment_tutorial_uses_this");

    b.begin_stop("beliefs");
    if (header) {
      rows_.add_part(b, header);
      b.note_reference(header);
    }
    const Widget left = game::parent(slots);
    const std::vector<Widget> kids = game::shown_children(left);
    for (std::size_t i = 0; i < kids.size(); ++i) {
      const Widget k = kids[i];
      if (k == slots) {
        walk(b, k);
      } else if (k == fulfillment) {
        fulfillment_rows(b, k);
      } else if (i + 1 < kids.size() && kids[i + 1] == slots && heading(b, k)) {
      } else {
        rows_.add_part(b, k);
      }
    }

    b.begin_stop("tenets");
    picking_ = false;
    walk(b, right);
    b.set_region(core::Key());

    // a tenet being added or swapped: focus to the list to pick from; back where it was when that ends
    if (picking_ && !was_picking_) {
      // on its first row, the heading ("Choose a Personal Tenet to replace ...")
      const std::vector<Widget> texts = game::texts_under(right);
      if (!texts.empty()) focus_row(rows_.id(rows_.item_of(texts.front())));
      else focus_stop(core::Key("tenets"));
    }
    else if (!picking_ && was_picking_ && back_) focus_row(*back_);
    was_picking_ = picking_;
  }

 private:
  // "Your Personal Tenets" and the slots used, one row: the words joined, Space the count's tooltip (the slots).
  bool heading(core::GraphBuilder& b, Widget box) {
    const std::vector<Widget> texts = game::texts_under(box);
    if (texts.size() != 2 || !game::all_where(box, game::is_button).empty()) return false;
    const std::string first = said(texts[0]), second = said(texts[1]);
    if (first.empty() || second.empty()) return false;
    b.note_reference(texts[0]);
    rows_.add(b, rows_.item_of(texts[1]), first + " " + second);
    return true;
  }

  // The fulfillment: its value and level as add_part reads them; the bar's threshold numbers and the level's picture
  // (a button with nothing to say) are not rows.
  void fulfillment_rows(core::GraphBuilder& b, Widget box) {
    const Widget window = rows_.surface().widget;
    for (Widget t : game::texts_under(box))
      if (core::is_number(said(t))) b.note_reference(t);
    for (Widget k : game::all_where(box, game::is_button))
      if (game::texts_under(k).empty() && rows_.nodes().tip_line(game::path(window, k), k, rows_.frame()).empty())
        b.note_reference(k);
    rows_.add_part(b, box);
  }

  // The rows under `w` in the game's order: a tenet as one row, a group of tenets as a region headed by its foldout,
  // the rest as add_part reads it.
  void walk(core::GraphBuilder& b, Widget w) {
    std::vector<Tenet> tenets;
    for (Widget button : game::every_where(w, game::is_button)) {
      Tenet t;
      if (tenet_of(button, &t)) tenets.push_back(t);
    }
    std::set<Widget> boxes;
    for (const Tenet& t : tenets) boxes.insert(t.box);
    walk_in(b, w, tenets, boxes);
  }

  void walk_in(core::GraphBuilder& b, Widget w, const std::vector<Tenet>& tenets, const std::set<Widget>& boxes) {
    const std::vector<Widget> kids = game::shown_children(w);
    bool holds_tenet = false;   // `w` is a tenet's entry: its buttons pick the tenet
    for (Widget k : kids) holds_tenet = holds_tenet || boxes.count(k) > 0;
    // a group: its first child a foldout button with words, the tenets after it
    if (!holds_tenet && kids.size() >= 2 && game::is_button(kids[0]) && !game::texts_under(kids[0]).empty() &&
        has_tenet(kids[1], boxes))
      b.set_region(core::Key("pb:group:" + game::path(rows_.surface().widget, w)));
    for (Widget k : kids) {
      if (boxes.count(k)) {
        for (const Tenet& t : tenets)
          if (t.box == k) add_tenet(b, t, holds_tenet ? w : nullptr);
      } else if (holds_tenet && game::is_button(k)) {
        // read by its tenet's row
      } else if (has_tenet(k, boxes)) {
        walk_in(b, k, tenets, boxes);
      } else if (game::first_where(k, is_doctrine)) {
        doctrines(b, k);
      } else {
        rows_.add_part(b, k);
      }
    }
  }

  // The Doctrines tab: a doctrine one row, "Equal, Known"; a category's name over its doctrines a context and a region.
  void doctrines(core::GraphBuilder& b, Widget w) {
    const std::vector<Widget> kids = game::shown_children(w);
    bool headed = false;
    for (std::size_t i = 0; i < kids.size(); ++i) {
      const Widget k = kids[i];
      if (is_doctrine(k)) {
        const std::vector<Widget> texts = game::texts_under(k);
        RowExtras extras;
        extras.tooltip_from = rows_.tooltip_holder(k, 8);
        b.note_reference(texts[1]);
        rows_.add(b, rows_.item_of(texts[0]), said(texts[0]) + ", " + said(texts[1]), extras);
      } else if (i + 1 < kids.size() && !has_button(k) && game::texts_under(k).size() == 1 &&
                 game::first_where(kids[i + 1], is_doctrine)) {
        const Widget t = game::texts_under(k).front();
        if (headed) b.pop_context();
        headed = !said(t).empty();
        b.note_reference(t);
        if (headed) {
          b.set_region(core::Key("pb:heading:" + game::path(rows_.surface().widget, t)));
          b.push_context(said(t));
        }
      } else if (game::first_where(k, is_doctrine)) {
        doctrines(b, k);
      } else {
        rows_.add_part(b, k);
      }
    }
    if (headed) b.pop_context();
  }

  static bool has_tenet(Widget w, const std::set<Widget>& boxes) {
    for (Widget box : boxes)
      if (box == w || game::is_under(box, w)) return true;
    return false;
  }

  // A tenet: "Name, Spiritual Fulfillment +10, Tenet Popularity: Popular (4)", then what it does. `entry`: the box
  // around the tenet's (in the list, its picking button and its tooltip; for a slot, the slot).
  void add_tenet(core::GraphBuilder& b, const Tenet& t, Widget entry) {
    const Widget window = rows_.surface().widget;
    const std::vector<Widget> words = game::texts_under(t.words);
    std::string label = said(words[0]);
    const std::vector<Widget> badges = game::texts_under(t.banner);
    std::string popularity;
    for (Widget badge : badges) {
      const std::string s = said(badge);
      if (!s.empty() && core::is_number(s)) {
        label += ", " + game::speakable(game::localize("game_concept_spiritual_fulfillment")) + " " + s;
      } else if (popularity.empty()) {
        popularity = rows_.nodes().tip_line(game::path(window, badge), badge, rows_.frame());
      }
    }
    if (!popularity.empty()) label += ", " + popularity;
    // Enter: the entry's button picking the tenet, shown while one is picked; else nothing (a slot's name)
    Widget press = words[0];
    if (entry)
      for (Widget k : game::shown_children(entry))
        if (game::is_button(k)) press = k;
    picking_ = picking_ || press != words[0];
    RowExtras extras;
    // Space: the tooltip on the tenet's box (a slot's) or on the entry around it (the list's)
    const bool own_tip = !rows_.nodes().tip_line(game::path(window, t.box), t.box, rows_.frame()).empty();
    extras.tooltip_from = own_tip || !entry ? t.box : entry;
    extras.description = said(words[1]);
    extras.named_from = popularity;   // the tooltip's line, said in the row
    for (Widget w : words) b.note_reference(w);
    for (Widget w : badges) b.note_reference(w);
    b.note_reference(t.banner);
    rows_.add(b, rows_.item_of(press), label, extras);
    // the rest of the box: a slot's Reject and Swap (read part by part: the row's tooltip is the whole box's, so the
    // box counts as read)
    for (Widget k : game::shown_children(t.box))
      if (k != t.words && !game::is_under(t.banner, k)) rows_.add_part(b, k);
  }

  WindowRows rows_;
  bool picking_ = false, was_picking_ = false;
  std::optional<core::ControlId> back_;   // the row focus was on when picking began
};

}  // namespace

void register_personal_beliefs(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<PersonalBeliefsScreen>());
}

}  // namespace ck3::app
