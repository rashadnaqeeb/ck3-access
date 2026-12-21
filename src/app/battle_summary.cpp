// A battle's result (`battle_summary` in `middle`, game/gui/window_battle_summary.gui; opened from the top bar's item
// after a battle of the player's ends, "Victory!" in Alerts, CBattleSummaryWindow).
//
// From the picture: each commander's portrait with their realm's coat of arms either side; between them the outcome
// ("Victory"), "Battle at Desmond" and the date, then what the player gained (gold, prestige, piety, war score,
// contribution: each a number over its word); a bar of each side's losses; each side's soldiers at the start, lost and
// surviving (numbers with only a tooltip to say which), the terrain between; Details opening the regiments and
// knights of both sides (tabs, a sort dropdown, phases); Dismiss, Go to location and Minimize.
//
// The model: one stop, the outcome, the battle and its date first, then the window down its tree
// (app/tree_reader.h), as the battle's own window is read: each number named by its box's tooltip ("Initial
// Soldiers: 683"), a gain by the word under it; in Details each list under its heading, each regiment or knight one
// row with its numbers.
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/game_text.h"
#include "core/graph_builder.h"
#include "core/message_builder.h"
#include "game/gui.h"
#include "game/scan.h"
#include "game/text.h"

namespace ck3::app {
namespace {

using game::Widget;

class BattleSummaryScreen : public ModelledScreen {
 public:
  BattleSummaryScreen()
      : ModelledScreen("battle_summary", "middle", "battle_summary"), rows_(*this, "bs:"), reader_(rows_, "bs:") {
    known_by({"CBattleSummaryWindow"});
    reader_.read_own = [this](core::GraphBuilder& b, Widget box) { return columns(b, box) || knight(b, box) || regiment(b, box); };
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget outcome = essential(window, "outcome");
    if (!outcome) return;
    rows_.begin(surface, current_frame());
    reader_.begin();
    b.begin_stop("battle");
    // first: what happened, where and when ("Victory", "Battle at Desmond", "27 March, 1067")
    for (Widget t : {outcome, part(window, "name"), part(window, "date")}) {
      if (!t) continue;
      rows_.add(b, rows_.item_of(t), game::speakable(game::raw_text(t)));
      b.note_reference(t);
    }
    reader_.read(b, window);
    reader_.finish(b);
    rows_.add_part(b, window);   // what the reading did not take
  }

 private:
  std::string tip_line(Widget w) { return rows_.nodes().tip_line(game::path(rows_.surface().widget, w), w, rows_.frame()); }

  // Details' two columns (soldiers or knights): a row of headings over a box of the two lists with a divider
  // between. Soldiers: two boxes, "Your Soldiers" beside "K/L" and "K/L" beside "Enemy Soldiers" (the heading is the
  // text with no tooltip); knights: three texts, "Your Knights (3)", "Kills", "(3) Enemy Knights" (the first and the
  // last). Each list is read under its heading, a context.
  bool columns(core::GraphBuilder& b, Widget box) {
    const std::vector<Widget> kids = game::shown_children(box);
    if (kids.size() != 2) return false;
    std::vector<Widget> heads;   // the heading row's children with words (spacers between them left out)
    for (Widget k : game::shown_children(kids[0]))
      if (!game::texts_under(k).empty() || game::is_text(k)) heads.push_back(k);
    std::string names[2];
    if (heads.size() == 3 && game::is_text(heads[0]) && game::is_text(heads[1]) && game::is_text(heads[2])) {
      names[0] = said(heads[0]);
      names[1] = said(heads[2]);
    } else if (heads.size() == 2) {
      for (int i = 0; i < 2; ++i) {
        const std::vector<Widget> texts = game::texts_under(heads[i]);
        if (texts.size() != 2) return false;
        for (Widget t : texts)
          if (tip_line(t).empty()) names[i] = said(t);
      }
    }
    if (names[0].empty() || names[1].empty()) return false;
    const Widget lists = game::first_where(kids[1], [](Widget w) {
      const std::vector<Widget> k = game::shown_children(w);
      return k.size() == 3 && !game::is_text(k[0]) && !game::is_text(k[2]) && game::texts_under(k[1]).empty() &&
             !game::texts_under(k[0]).empty();
    });
    if (!lists) return false;
    const std::vector<Widget> sides = game::shown_children(lists);
    b.note_reference(kids[0]);   // the headings: said as the contexts
    in_columns_ = true;
    for (int i = 0; i < 2; ++i) {
      b.push_context(names[i]);
      reader_.read(b, sides[i == 0 ? 0 : 2]);
      b.pop_context();
    }
    in_columns_ = false;
    rows_.add_part(b, box);   // what the reading did not take
    return true;
  }

  // A knight in Details: the person, their numbers after them as their caption, each after its tooltip's first line
  // ("Total kills, 14, Prowess, 14"); the short name printed beside the portrait is theirs.
  bool knight(core::GraphBuilder& b, Widget box) {
    if (!in_columns_ || game::is_portrait(box)) return false;
    const std::vector<Widget> people = game::portraits_under(box);
    if (people.size() != 1) return false;
    core::MessageBuilder m;
    int counted = 0;
    for (Widget t : game::texts_under(box)) {
      if (game::is_under(t, people.front())) continue;
      const std::string s = said(t);
      if (!core::is_number(s) || core::is_opinion(s)) continue;   // their opinion: add_person reads it
      const std::string line = tip_line(t);
      if (line.empty()) return false;
      m.list_item().fragment(line).list_item().fragment(s);
      ++counted;
    }
    if (counted == 0) return false;
    rows_.add_person(b, people.front(), people.front(), m.build());
    b.note_reference(box);
    return true;
  }

  // A regiment in Details (a name and its numbers, each number with a tooltip of its own saying what it counts): one
  // row, the name first, then each number after its tooltip's first line ("Levies, Total kills, 73, Troops count,
  // 453/480, Total losses, 78"). The enemy's side is drawn mirrored: its numbers come in the tree's order.
  bool regiment(core::GraphBuilder& b, Widget box) {
    if (game::is_text(box) || game::is_button(box)) return false;
    if (game::first_where(box, [](Widget w) { return game::is_button(w); })) return false;
    Widget name = nullptr;
    std::vector<std::pair<Widget, std::string>> numbers;
    for (Widget t : game::texts_under(box)) {
      const std::string s = said(t);
      if (s.empty()) continue;
      if (!core::is_number(s) && !core::is_fraction(s)) {   // "453/480" is a number here
        if (name) return false;
        name = t;
        continue;
      }
      const std::string line = tip_line(t);
      if (line.empty()) return false;
      numbers.emplace_back(t, line);
    }
    if (!name || numbers.size() < 2) return false;
    core::MessageBuilder m;
    m.list_item().fragment(said(name));
    for (const auto& [t, line] : numbers) m.list_item().fragment(line).list_item().fragment(said(t));
    RowExtras extras;
    extras.tooltip_from = name;
    rows_.add(b, rows_.item_of(name), m.build(), extras);
    b.note_reference(box);
    return true;
  }

  static std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

  bool in_columns_ = false;   // reading Details' two lists

  WindowRows rows_;
  TreeReader reader_;
};

}  // namespace

void register_battle_summary(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<BattleSummaryScreen>());
}

}  // namespace ck3::app
