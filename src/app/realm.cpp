// The Realm window (`my_realm_window` in `windows_layer`, game/gui/window_my_realm.gui; F2). Known by its view,
// CMyRealmWindow. build/research/realm_council_court.md has the file read whole.
//
// From the picture (2026-12-20, the walk save's petty king): "Your Realm" over the window; the realm's coat of arms,
// its crown authority's icon, "Petty Kingdom of Munster", "Feudal Duchy", "Realm Size: 3", Power Sharing; four
// tabs (Domain, Subjects, Laws, Succession); the tab's body, scrolling; and under it, always, "Your Income:" over a
// small table: columns Vassals, Tributaries, Domain, a row of taxes and a row of levies, each row named only by a
// picture (a coin, a soldier).
//
// The model, in the window's column: the realm (everything over the tabs), the tabs, the tab's body (a card a person:
// their row, their skills, the rest of the card; the rest as the fallback reads it), and the income, a row a cell:
// "Taxes, Vassals, 0.7". The rows of that table are named by the game's own words for them (MY_REALM_WINDOW_TAXES:
// its icon's tooltip in the .gui, which the row's type never shows).
#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/game_text.h"
#include "core/graph_builder.h"
#include "core/message_builder.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

// A localization of the game whose words are concepts ("@gold_icon! [taxes|E]"): the concepts' names.
std::string concept_words(const std::string& key) {
  const std::string raw = game::localize(key);
  std::string out;
  for (std::size_t i = 0; i < raw.size();) {
    if (raw[i] == '[') {
      const std::size_t bar = raw.find('|', i), end = raw.find(']', i);
      if (end == std::string::npos) break;
      const std::string concept_key = raw.substr(i + 1, (bar < end ? bar : end) - i - 1);
      const std::string name = game::localize("game_concept_" + concept_key);
      if (!name.empty()) out += (out.empty() ? "" : " ") + name;
      i = end + 1;
      continue;
    }
    i++;
  }
  return out;
}

class RealmScreen : public ModelledScreen {
 public:
  RealmScreen() : ModelledScreen("realm", "windows_layer", "my_realm_window") { known_by({"CMyRealmWindow"}); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    // the column: the tabs' box is in it (a merchant's tabs are others: found by their box, not their names)
    const Widget body = essential(window, "my_realm_body_tutorial_uses_this");
    if (!body) return;
    const Widget column = game::parent(body);
    std::vector<Widget> before, after;
    Widget tabs = nullptr;
    bool past = false;
    for (Widget k : game::shown_children(column)) {
      if (k == body) { past = true; continue; }
      if (past) { after.push_back(k); continue; }
      if (Parts::optional(k, "header_text")) { b.note_reference(k); continue; }   // the title and Close
      // the tabs: a box of tab buttons ("Domain"...); every ruler's window has one
      if (!tabs && game::first_where(k, [](Widget w) { return game::is_button(w) && game::pressed_in(w).has_value() &&
                                                              game::pressed_in(w).value(); }) &&
          game::shown_children(k).size() >= 2 && is_tab_row(k)) {
        tabs = k;
        continue;
      }
      before.push_back(k);
    }
    // the realm: what is over the tabs
    b.begin_stop("realm");
    std::vector<Widget> top;   // the tab's own top part, after the tabs (Subjects' opinion, filters)
    bool tabs_seen = false;
    for (Widget k : game::shown_children(column)) {
      if (k == tabs) { tabs_seen = true; continue; }
      if (k == body) break;
      if (std::find(before.begin(), before.end(), k) == before.end()) continue;
      if (tabs_seen) top.push_back(k);
      else rows_.add_part(b, k);
    }
    if (tabs) {
      b.begin_stop("tabs");
      rows_.add_part(b, tabs);
    }
    // the tab's body: its top part, then what scrolls
    b.begin_stop("body");
    for (Widget k : top) rows_.add_part(b, k);
    body_part(b, body);
    // the income, and what is owed to a liege
    for (Widget k : after) income(b, k);
  }

 private:
  // A row of tab buttons: every shown child holds a button and a text or a tooltip.
  static bool is_tab_row(Widget box) {
    for (Widget k : game::shown_children(box))
      if (!game::is_button(k)) return false;
    return true;
  }

  // What scrolls, in the game's order, each list's entries whole (a vassal's card: who, their skills, their title,
  // their directive and contract, what they owe), and each law that can be changed as one row.
  void body_part(core::GraphBuilder& b, Widget body) {
    for (Widget grid : game::all_where(body, [](Widget w) { return game::is_grid(w); })) game::build_whole(grid);
    laws_ = law_items(body);
    read(b, body);
  }

  void read(core::GraphBuilder& b, Widget part) {
    const auto special = [this](Widget w) { return game::is_grid(w) || is_law(w); };
    for (Widget k : game::shown_children(part)) {
      if (game::is_grid(k)) {
        for (Widget entry : game::shown_children(k)) card(b, entry);
      } else if (is_law(k)) {
        law(b, k);
      } else if (game::first_where(k, special)) {
        read(b, k);
      } else {
        rows_.add_part(b, k);
      }
    }
  }

  // A law with its group's name ("Succession Law:" over "Confederate Partition", the law's text a link of the
  // game's to the law), in a card the whole of which is a button that opens the law's change window: the card.
  struct Law { Widget card, group, name, button; };
  std::vector<Law> laws_;
  bool is_law(Widget w) const {
    for (const Law& l : laws_) if (l.card == w) return true;
    return false;
  }
  std::vector<Law> law_items(Widget body) {
    std::vector<Law> out;
    for (Widget t : game::every_where(body, [](Widget w) { return game::is_text(w) && !game::hidden(w); })) {
      bool law = false;
      for (const core::TextLink& l : core::clean_game_text(game::raw_text(t)).links) law = law || l.kind == "LAW";
      if (!law) continue;
      // the group's name: the text before it in its box, ending in a colon
      Widget group = nullptr;
      for (Widget k : game::shown_children(game::parent(t))) {
        if (k == t) break;
        if (game::is_text(k)) group = k;
      }
      if (!group || !said(group).ends_with(":")) continue;
      // the card: the nearest box around them with a shown button
      const auto shown_button = [](Widget w) { return game::is_button(w) && !game::hidden(w); };
      Widget card = game::parent(game::parent(t));
      while (card && card != body && !game::first_where(card, shown_button)) card = game::parent(card);
      if (!card || card == body) continue;
      out.push_back({card, group, t, game::first_where(card, shown_button)});
    }
    return out;
  }
  // "Succession Law: Confederate Partition", the button that opens its change window (disabled when it cannot be
  // changed). The number beside it (how many laws there are to change to, `GetNumberOfAvailableLaws`) has no words
  // of the game's to say it by: left out (docs/questions.md); the rest of the card as it is.
  void law(core::GraphBuilder& b, Widget card) {
    for (const Law& l : laws_) {
      if (l.card != card) continue;
      RowExtras extras;
      extras.tooltip_from = l.name;
      rows_.add(b, rows_.item_of(l.button), said(l.group) + " " + said(l.name), extras);
      b.note_reference(l.group);
      b.note_reference(l.name);
      for (Widget k : game::all_where(card, [](Widget w) { return game::is_button(w); })) b.note_reference(k);
      for (Widget k : game::texts_under(card))
        if (core::is_number(said(k))) b.note_reference(k);
    }
    rows_.add_part(b, card);
  }

  // An entry with a person in it: a region of its own, the person first (their name, age, relation, opinion), their
  // skills in one row, then the rest of the card as it is.
  void card(core::GraphBuilder& b, Widget entry) {
    const std::vector<Widget> people = game::portraits_under(entry);
    if (people.empty()) { rows_.add_part(b, entry); return; }
    b.set_region(core::Key("rw:card:" + game::path(rows_.surface().widget, entry)));
    // the person's row claims the smallest box with their opinion in it, not the card: the card's other controls
    // (their title, a directive, the contract) are rows of their own
    Widget own = people.front();
    while (own != entry && game::parent(own)) {
      bool opinion = false;
      for (Widget t : game::texts_under(own)) opinion = opinion || core::is_opinion(said(t));
      if (opinion) break;
      own = game::parent(own);
    }
    rows_.add_person(b, people.front(), own == entry ? entry : game::parent(own));
    // the relation printed on the card: the person's row says it
    if (const Widget relation = Parts::optional(entry, "character_relation")) b.note_reference(relation);
    // their title's coat of arms, beside the portrait (in the person's box)
    for (Widget coat : game::all_where(entry, [](Widget w) { return game::is_coat_of_arms(w); }))
      if (!game::is_under(coat, people.front())) rows_.add_tip(b, coat);
    // the name printed over the card: the person's row says it
    if (const Widget name = game::first_where(entry, [](Widget w) { return game::is_text(w); }))
      if (!game::is_under(name, people.front())) b.note_reference(name);
    if (const Widget skills = Parts::optional(entry, "skills_grid")) {   // a card without skills (a mod's) has none
      static const char* const kSkills[] = {"diplomacy", "martial", "stewardship", "intrigue", "learning"};
      const std::vector<Widget> values = game::texts_under(skills);
      core::MessageBuilder m;
      for (std::size_t i = 0; i < values.size(); i++) {
        const std::string name = i < 5 ? game::localize(std::string("game_concept_") + kSkills[i]) : std::string();
        m.list_item().fragment(name.empty() ? said(values[i]) : name + " " + said(values[i]));
      }
      if (!values.empty()) rows_.add(b, rows_.item_of(skills), m.build());
    }
    // the rest of the card in the game's order, what they owe last (it is printed last)
    const std::vector<std::pair<game::Item, std::string>> owed = obligations(b, entry);
    rows_.add_part(b, entry);
    for (const auto& [item, label] : owed) rows_.add(b, item, label);
    b.set_region(core::Key());
  }

  // "Your Income:" over a table whose rows are named by pictures: a row a cell, "Taxes, Vassals, 0.7".
  void income(core::GraphBuilder& b, Widget footer) {
    static const char* const kRows[] = {"MY_REALM_WINDOW_TAXES", "MY_REALM_WINDOW_LEVIES", "MY_REALM_WINDOW_HERD",
                                        "MY_REALM_WINDOW_BARTER_GOODS"};
    // the table's rows: boxes whose first child is a picture, with numbers after it; hidden ones count, for the
    // names (a nomad's herd, barter goods)
    const auto is_row = [](Widget w) {
      const std::vector<Widget> kids = game::children(w);
      return kids.size() >= 3 && !game::is_button(w) && game::class_name(kids.front()) == "CPdxGuiIcon";
    };
    std::vector<Widget> rows;
    if (const Widget first = game::first_where(footer, is_row))
      for (Widget k : game::children(game::parent(first)))
        if (is_row(k)) rows.push_back(k);
    if (rows.empty()) { b.begin_stop("income"); rows_.add_part(b, footer); return; }
    // the headings: the texts of the box before the first row
    std::vector<std::string> headings;
    if (const Widget box = game::parent(rows.front())) {
      Widget prev = nullptr;
      for (Widget k : game::children(box)) {
        if (k == rows.front()) break;
        if (!game::hidden(k)) prev = k;
      }
      if (prev)
        for (Widget t : game::texts_under(prev)) {
          headings.push_back(said(t));
          b.note_reference(t);
        }
    }
    b.begin_stop("income");
    // the title ("Your Income:"), as the stop's context
    std::string title;
    for (Widget t : game::texts_under(footer)) {
      if (game::is_under(t, game::parent(rows.front())) && !headings.empty()) {
        bool heading = false;
        for (const std::string& h : headings) heading = heading || h == said(t);
        if (heading) continue;
      }
      title = said(t);
      b.note_reference(t);
      break;
    }
    if (!title.empty()) b.push_context(title);
    for (std::size_t r = 0; r < rows.size(); r++) {
      if (game::hidden(rows[r])) continue;
      const std::string name = r < 4 ? concept_words(kRows[r]) : std::string();
      const std::vector<Widget> cells = game::texts_under(rows[r]);
      for (std::size_t c = 0; c < cells.size(); c++) {
        core::MessageBuilder m;
        if (!name.empty()) m.list_item().fragment(name);
        if (c < headings.size() && !headings[c].empty()) m.list_item().fragment(headings[c]);
        m.list_item().fragment(said(cells[c]));
        rows_.add(b, rows_.item_of(cells[c]), m.build());
      }
      b.note_reference(rows[r]);
    }
    if (!title.empty()) b.pop_context();
    rows_.add_part(b, footer);   // anything else: what is owed to a liege, its contract buttons
  }

  // What a subject owes ("Normal", by a coin, and "+0.1"): named by the obligation the level's link is of ("Taxes,
  // Normal, +0.1"; the link's key, `feudal_government_taxes`, localizes to its concept).
  // Noted as read; the rows are returned, to be added.
  std::vector<std::pair<game::Item, std::string>> obligations(core::GraphBuilder& b, Widget entry) {
    std::vector<std::pair<game::Item, std::string>> out;
    for (Widget t : game::every_where(entry, [](Widget w) { return game::is_text(w) && !game::hidden(w); })) {
      std::string name;
      for (const core::TextLink& l : core::clean_game_text(game::raw_text(t)).links)
        if (l.kind == "OBLIGATION_LEVEL") name = concept_words(l.key.substr(0, l.key.find(',')));
      if (name.empty()) continue;
      core::MessageBuilder m;
      m.list_item().fragment(name).list_item().fragment(said(t));
      // the amount, the next text in the level's box
      bool after = false;
      for (Widget k : game::shown_children(game::parent(t))) {
        if (k == t) { after = true; continue; }
        if (!after || !game::is_text(k)) continue;
        if (core::is_number(said(k))) {
          m.list_item().fragment(said(k));
          b.note_reference(k);
        }
        break;
      }
      b.note_reference(t);
      out.emplace_back(rows_.item_of(t), m.build());
    }
    return out;
  }

  WindowRows rows_{*this, "rw:"};
};

}  // namespace

void register_realm(core::ScreenManager& screens) { screens.register_screen(std::make_unique<RealmScreen>()); }

}  // namespace ck3::app
