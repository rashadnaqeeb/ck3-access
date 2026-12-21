#include "app/tree_reader.h"

#include <string>
#include <vector>

#include "app/item_nodes.h"
#include "core/game_text.h"
#include "core/message_builder.h"

namespace ck3::app {

using game::Widget;

static std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

// A box of the open tab, read down its tree. A text that is the only one among its box's children, with a list
// after it, heads what follows (a context and a region), and so does a button with words before a list ("Main
// Doctrines": View All Doctrines). A list of entries is read an entry a row; a portrait is a person under the
// words of their box ("Head of Faith"); a row of trait icons (the sins, the virtues) each icon by its tooltip,
// under its name; a box of words is read as the window's rows read it ("Divergence: 37%").
void TreeReader::read(core::GraphBuilder& b, Widget box) {
  if (game::is_portrait(box) || b.references().count(box)) return;   // a box read already (a window's header)
  if (read_own && read_own(b, box)) return;
  // a box whose one child was read already (a window's header alone in its box): nothing more (as an entry it would
  // read the header's Close again)
  if (const std::vector<Widget> only = game::shown_children(box); only.size() == 1 && b.references().count(only[0]))
    return;
  const std::vector<Widget> portraits = game::portraits_under(box);
  if (portraits.size() == 1 && holds_caption(b, box, portraits.front())) { person(b, box, portraits.front()); return; }
  // a portrait's own box (a holy order's leader): their opinion is in it; then a coat of arms beside them (the
  // House window's dynasty head). A portrait that names no one (an activity's host beside its intents, with no
  // tooltip) is not a row, and its box is read on as any other.
  if (portraits.size() == 1 && game::parent(portraits.front()) == box && rows_.add_person(b, portraits.front(), box)) {
    for (Widget coat : game::all_where(box, [](Widget w) { return game::is_coat_of_arms(w); })) rows_.add_tip(b, coat);
    return;
  }
  if (said_elsewhere && said_elsewhere(box)) { for (Widget t : game::texts_under(box)) b.note_reference(t); return; }
  if (is_icon_row(box)) { icons(b, box); return; }
  if (is_entry_list(box)) {
    for (Widget k : game::shown_children(box))
      if (!(read_own && read_own(b, k))) entry(b, k);   // the model's own reading first, for an entry too
    return;
  }
  if (is_label_pair(box)) { entry(b, box); return; }
  if (const Widget icons_box = captioned_icons(box)) {
    // words ending in a colon over pictures ("Terrain Effects:" and an icon per terrain): each picture a row by its
    // tooltip ("In Hills. Toughness: +8") under the words
    const Widget text = game::texts_under(box).front();
    b.note_reference(text);
    b.push_context(captions::without_colon(said(text)));
    for (Widget k : game::shown_children(icons_box)) rows_.add_tip(b, k);
    b.pop_context();
    b.note_reference(icons_box);
    return;
  }
  if (!game::is_text(box) && game::texts_under(box).size() == 1 && icon_then_words(box)) {
    // a bare number is named as the window's rows name one (by the tooltip of a small box around it: "Damage: 10")
    const std::string words = said(game::texts_under(box).front());
    if (core::is_number(words) || core::is_fraction(words)) number(b, box);   // "Damage: 10", "Supplies: 180/180"
    else entry(b, box);
    return;
  }
  if (game::is_button(box)) { rows_.add_part(b, box); return; }
  const std::vector<Widget> kids = game::shown_children(box);
  int texts = 0;
  for (Widget k : kids) texts += game::is_text(k) ? 1 : 0;
  if (texts > 1) { rows_.add_part(b, box); return; }
  bool headed = false;   // a heading heads the rest of its own box
  for (std::size_t i = 0; i < kids.size(); ++i) {
    const Widget k = kids[i];
    if (b.references().count(k)) continue;   // read already (a list's heading the model reads)
    bool list_after = false;
    for (std::size_t j = i + 1; j < kids.size() && !list_after; ++j)
      list_after = game::first_where(kids[j], [](Widget w) { return is_entry_list(w); }) != nullptr;
    // a word (a text, or a box of only that text), then the next box with words holding only a number nothing names
    // ("Unraised" over "480/480"; spacers between): one row
    if (!list_after && !game::is_button(k)) {
      const std::vector<Widget> words = game::is_text(k) ? std::vector<Widget>{k} : game::texts_under(k);
      std::size_t next = i + 1;
      while (next < kids.size() && game::texts_under(kids[next]).empty() && !game::is_text(kids[next])) ++next;
      if (words.size() == 1 && next < kids.size() &&
          !game::first_where(k, [](Widget w) { return game::is_button(w); }) && joins_number(words.front(), kids[next])) {
        const Widget number = game::texts_under(kids[next]).front();
        core::MessageBuilder m;
        m.list_item().fragment(said(words.front())).list_item().fragment(said(number));
        rows_.add(b, rows_.item_of(words.front()), m.build());
        b.note_reference(k);
        b.note_reference(kids[next]);
        i = next;
        continue;
      }
    }
    if (game::is_text(k)) {
      if (list_after) headed = heading(b, k, said(k)) || headed;
      else rows_.add_part(b, k);
      continue;
    }
    if (game::is_button(k) && list_after) {
      const game::Item item = rows_.item_of(k);
      if (!item.label.empty()) {
        headed = heading(b, k, item.label) || headed;
        rows_.add(b, item, item.label);
      }
      continue;
    }
    read(b, k);
  }
  if (headed && heading_) {
    b.pop_context();
    b.set_region(core::Key(prefix_ + "after:" + game::path(rows_.surface().widget, box)));
    heading_ = false;
  }
}

bool TreeReader::heading(core::GraphBuilder& b, Widget w, const std::string& words) {
  if (words.empty()) return false;
  if (heading_) b.pop_context();
  b.set_region(core::Key(prefix_ + "heading:" + game::path(rows_.surface().widget, w)));
  b.push_context(words);
  heading_ = true;
  b.note_reference(w);
  // a text inside the heading's text (the Culture window's "5/6" in "Traditions"): the region's first row, with its
  // own tooltip
  if (game::is_text(w))
    for (Widget t : game::every_where(w, [](Widget x) { return game::is_text(x); })) {   // texts_under stops at w
      if (t == w || said(t).empty()) continue;
      rows_.add(b, rows_.item_of(t), said(t));
    }
  return true;
}

void TreeReader::icons(core::GraphBuilder& b, Widget box) {
  const std::string caption = icon_row_caption ? icon_row_caption(box) : std::string();
  if (!caption.empty()) b.push_context(caption);
  for (Widget k : game::shown_children(box)) rows_.add_tip(b, k);
  if (!caption.empty()) b.pop_context();
  b.note_reference(box);
}

// A person's box: the portrait, and beside it the words that say who they are here and their buttons.
// (words of their own: not in their portrait's box, not a number, not on a button: a holy order's name is on the
// order's button beside its leader)
void TreeReader::number(core::GraphBuilder& b, Widget box) {
  // the box's own tooltip names it ("Damage: 10"), else one on a box inside it around the number (a fort's level: the
  // tooltip on the hbox of its icon and "2", inside a box that places it), else the box is read as the window's rows
  // read it. Never its parent: the parent's other children are read after it, and would be read twice (the siege
  // window's loot beside its fort level).
  const Widget text = game::texts_under(box).front();
  const std::string n = said(text);
  Widget holder = box;
  std::string line = rows_.nodes().tip_line(game::path(rows_.surface().widget, box), box, rows_.frame());
  if (line.empty())
    for (Widget p = game::parent(text); p && p != box && line.empty(); p = game::parent(p)) {
      line = rows_.nodes().tip_line(game::path(rows_.surface().widget, p), p, rows_.frame());
      holder = p;
    }
  if (line.empty()) { rows_.add_part(b, box); return; }
  core::MessageBuilder m;
  if (line.find(n) != std::string::npos) m.list_item().fragment(line);
  else m.list_item().fragment(line).list_item().fragment(n);
  RowExtras extras;
  extras.tooltip_from = holder;
  extras.named_from = line;
  rows_.add(b, rows_.item_of(text), m.build(), extras);
  b.note_reference(box);
}

bool TreeReader::joins_number(Widget text, Widget box) {
  // the text has no tooltip; the box's one text is a bare number, with no tooltip on it or on a box up to `box`, and
  // nothing to press
  const auto tip = [this](Widget w) {
    return !rows_.nodes().tip_line(game::path(rows_.surface().widget, w), w, rows_.frame()).empty();
  };
  const std::string words = said(text);
  if (words.empty() || core::is_number(words) || core::is_fraction(words) || tip(text)) return false;
  if (game::is_text(box) || game::is_button(box) || game::first_where(box, [](Widget w) { return game::is_button(w); }))
    return false;
  const std::vector<Widget> texts = game::texts_under(box);
  if (texts.size() != 1) return false;
  const std::string n = said(texts.front());
  if (!core::is_number(n) && !core::is_fraction(n)) return false;
  for (Widget p = texts.front(); p; p = game::parent(p)) {
    if (tip(p)) return false;
    if (p == box) break;
  }
  return true;
}

bool TreeReader::icon_then_words(Widget box) {
  // its one text, and at most one button, with no words, before it (the ethos's icon; not Customize House after the
  // house's name, nor a coat of arms)
  const Widget text = game::texts_under(box).front();
  const auto buttons = game::all_where(box, [](Widget w) { return game::is_button(w); });
  if (buttons.empty()) return true;
  if (buttons.size() > 1 || !game::texts_under(buttons.front()).empty() || game::is_coat_of_arms(buttons.front()))
    return false;
  for (Widget p = text; p && p != box; p = game::parent(p))
    for (Widget k : game::shown_children(game::parent(p))) {
      if (k == p) break;
      if (k == buttons.front() || game::is_under(buttons.front(), k)) return true;
    }
  return false;
}

bool TreeReader::holds_caption(const core::GraphBuilder& b, Widget box, Widget portrait) {
  // exactly one such text: a box of several is a part about someone, not their caption (the House window's
  // dynasty, with its head's portrait among its words)
  const auto read_already = [&](Widget t) {
    for (Widget p = t; p && p != box; p = game::parent(p))
      if (b.references().count(p)) return true;
    return false;
  };
  int captions = 0;
  for (Widget t : game::texts_under(box)) {
    if (game::is_under(t, game::parent(portrait)) || core::is_number(said(t)) || said(t).empty() || read_already(t))
      continue;
    if (!game::first_where(box, [t](Widget w) { return game::is_button(w) && game::is_under(t, w); })) ++captions;
  }
  return captions == 1;
}

void TreeReader::person(core::GraphBuilder& b, Widget box, Widget portrait) {
  std::string caption;
  for (Widget t : game::texts_under(box)) {
    if (game::is_under(t, game::parent(portrait)) || game::first_where(box, [t](Widget w) {
          return game::is_button(w) && game::is_under(t, w);
        }))
      continue;
    const std::string s = said(t);
    if (s.empty() || core::is_number(s)) continue;
    caption = s;
    b.note_reference(t);
    break;
  }
  // their opinion is in the portrait's own box; the buttons beside them are rows of their own
  rows_.add_person(b, portrait, game::parent(portrait), caption);
  rows_.add_part(b, box);
}

// Trait icons in a row with no words (the sins, the virtues).
Widget TreeReader::captioned_icons(Widget box) {
  // the box's one text, at any depth, then beside it a box of nothing but icons
  if (game::is_text(box) || game::texts_under(box).size() != 1) return nullptr;
  const Widget text = game::texts_under(box).front();
  const std::string s = said(text);
  if (s.empty() || captions::without_colon(s) == s) return nullptr;
  const std::vector<Widget> kids = game::shown_children(game::parent(text));
  for (std::size_t i = 0; i + 1 < kids.size(); ++i) {
    if (kids[i] != text) continue;
    const std::vector<Widget> icons = game::shown_children(kids[i + 1]);
    if (icons.empty()) return nullptr;
    for (Widget k : icons)
      if (game::class_name(k) != "CPdxGuiIcon") return nullptr;
    return kids[i + 1];
  }
  return nullptr;
}

bool TreeReader::is_icon_row(Widget box) {
  const std::vector<Widget> kids = game::shown_children(box);
  if (kids.size() < 2 || !game::texts_under(box).empty()) return false;
  for (Widget k : kids)
    if (game::class_name(k) != "CPdxGuiIcon") return false;
  return true;
}

// A list of entries, each with words of its own (the tenets' cards, a group of doctrines): a grid or a flow of
// children alike, each holding text, none a text itself.
bool TreeReader::is_entry_list(Widget box) {
  if (!game::is_grid(box) && game::class_name(box) != "CPdxGuiFlowContainer") return false;
  const std::vector<Widget> kids = game::shown_children(box);
  if (kids.empty() || (kids.size() == 1 && !game::is_grid(box))) return false;
  for (Widget k : kids)
    if (game::is_text(k) || game::texts_under(k).empty() || game::class_name(k) != game::class_name(kids.front()))
      return false;
  return true;
}

// A doctrine's kind over its value ("Marriage Type" over "Monogamous"), Spiritual Fulfillment over "Penitent": a box
// of two texts, its other children empty spacers.
bool TreeReader::is_label_pair(Widget box) {
  std::vector<Widget> texts;
  for (Widget k : game::shown_children(box)) {
    if (game::is_text(k)) { texts.push_back(k); continue; }
    if (!game::texts_under(k).empty() || game::first_where(k, [](Widget w) { return game::is_button(w); })) return false;
  }
  if (texts.size() != 2) return false;
  // two texts each with a tooltip of its own are two rows ("Knights: 4/4" and "Knight Effectiveness: 100%")
  const auto tip = [this](Widget t) {
    return !rows_.nodes().tip_line(game::path(rows_.surface().widget, t), t, rows_.frame()).empty();
  };
  return !(tip(texts[0]) && tip(texts[1]));
}

// One entry: its words together, its tooltip (on the entry's first widget that has one) on Space, Enter its button.
void TreeReader::entry(core::GraphBuilder& b, Widget k) {
  if (!game::portraits_under(k).empty()) {   // a holy order: itself, then its leader, then the rest, each a row
    for (Widget c : game::shown_children(k)) read(b, c);
    rows_.add_part(b, k);
    return;
  }
  std::vector<std::string> parts;
  Widget first = nullptr;
  std::string pending;   // a label ending in a colon is joined to what follows it ("Divergence: 37%")
  for (Widget t : game::texts_under(k)) {
    const std::string s = said(t);
    if (s.empty()) continue;
    if (!first) first = t;
    if (s.ends_with(':')) { pending += s + " "; continue; }
    // a value that starts with the colon is joined to the label before it ("Kills" then ": 0": "Kills: 0")
    if (s.starts_with(':') && pending.empty() && !parts.empty()) { parts.back() += s; continue; }
    parts.push_back(pending + s);
    pending.clear();
  }
  if (!pending.empty()) parts.push_back(pending.substr(0, pending.size() - 1));
  core::MessageBuilder m;
  for (const std::string& part : parts) m.list_item().fragment(part);
  if (!first) { rows_.add_part(b, k); return; }
  const Widget button = game::first_where(k, [](Widget w) { return game::is_button(w); });
  RowExtras extras;
  extras.tooltip_from = rows_.tooltip_holder(k, 40);
  std::string label = m.build();
  // an entry whose words are one number: named by its tooltip's one line with that number in it ("Your Routed
  // Casualties: 0", "Total Soldiers: 683/683": a side of a battle)
  if (const std::string n = said(first); extras.tooltip_from && label == n && core::is_number(n)) {
    std::string found;
    int lines = 0;
    for (const std::string& line : rows_.nodes().tip_lines(game::path(rows_.surface().widget, extras.tooltip_from),
                                                          extras.tooltip_from, rows_.frame()))
      if (core::has_number(line, n)) { found = line; ++lines; }
    if (lines == 1) {
      label = found;
      extras.named_from = found;
    }
  }
  rows_.add(b, rows_.item_of(button ? button : first), label, extras);
  b.note_reference(k);
}

void TreeReader::finish(core::GraphBuilder& b) {
  if (heading_) b.pop_context();
  heading_ = false;
  b.set_region(core::Key());
}

}  // namespace ck3::app
