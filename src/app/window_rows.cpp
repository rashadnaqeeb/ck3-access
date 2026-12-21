#include "app/window_rows.h"

#include "game/record.h"
#include "game/text.h"

#include <algorithm>
#include <vector>

#include "core/controls.h"
#include "core/game_text.h"
#include "core/loc.h"
#include "core/message_builder.h"

namespace ck3::app {

void skill_fragments(core::MessageBuilder& m, game::Widget skills) {
  static const char* const kSkills[] = {"diplomacy", "martial", "stewardship", "intrigue", "learning"};
  const std::vector<game::Widget> values = game::texts_under(skills);
  for (std::size_t i = 0; i < values.size(); i++) {
    const std::string value = game::speakable(game::raw_text(values[i]));
    const std::string name = i < 5 ? game::speakable(game::localize(std::string("game_concept_") + kSkills[i])) : std::string();
    m.list_item().fragment(name.empty() ? value : name + " " + value);
  }
}

using game::Widget;

core::NodeVtablePtr WindowRows::row(const game::Item& item, const std::string& label, const RowExtras& extras) {
  core::NodeVtablePtr vt = nodes_.node(surface_, item, label, extras);
  for (const auto& [from, to] : presses_) {
    if (from != item.widget) continue;
    const game::Kept kept = game::keep(to);
    vt->on_activate = [kept] {
      if (const Widget p = game::still(kept); p && game::is_button(p) && !game::disabled(p)) game::click(p);
    };
  }
  for (const auto& [w, expression] : selected_) {
    if (w != item.widget) continue;
    const game::Kept kept = game::keep(w);
    vt->announcements.push_back(core::controls::selected_part([kept, expression] {
      const Widget now = game::still(kept);
      return now && game::text::evaluate_in(now, expression) == "1";
    }));
  }
  return vt;
}

void WindowRows::add(core::GraphBuilder& b, const game::Item& item, const std::string& label, const RowExtras& extras) {
  for (const auto& [w, named] : names_)
    if (w == item.widget && !named.empty()) {
      b.add_item(id(item), row(item, named, extras));
      return;
    }
  if (!label.empty()) b.add_item(id(item), row(item, label, extras));
}

std::string WindowRows::evaluated(Widget w, const std::string& expression) {
  const std::string key = game::path(surface_.widget, w) + "|" + expression;
  auto it = evaluated_.find(key);
  constexpr int kLifetime = 120;   // frames: about two seconds, as a tooltip line is kept
  if (it != evaluated_.end() && it->second.widget == w && it->second.generation == game::record::generation() &&
      frame_ - it->second.frame <= kLifetime && frame_ >= it->second.frame)
    return it->second.text;
  std::string said = game::speakable(game::text::evaluate_in(w, expression));
  evaluated_[key] = Evaluated{w, frame_, game::record::generation(), said};
  return said;
}

Widget WindowRows::tooltip_holder(Widget w, std::size_t limit) {
  std::vector<Widget> look{w};
  for (std::size_t i = 0; i < look.size() && i < limit; ++i) {
    if (!nodes_.tip_line(game::path(surface_.widget, look[i]), look[i], frame_).empty()) return look[i];
    for (Widget k : game::shown_children(look[i])) look.push_back(k);
  }
  return nullptr;
}

std::string WindowRows::add_tip(core::GraphBuilder& b, Widget w) {
  if (const Widget holder = tooltip_holder(w, 16)) w = holder;
  game::Item item = item_of(w);
  const std::string first = nodes_.tip_line(item.key, w, frame_);
  RowExtras extras;
  extras.named_from = first;
  add(b, item, first, extras);
  return first;
}

namespace {
bool ends_in_colon(const std::string& s) {
  return s.ends_with(":") || s.ends_with("\xEF\xBC\x9A");   // the full-width colon too
}
bool has_digit(const std::string& s) {
  return std::any_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}
// Two widgets whose nearest common box is at most two levels above each (a label and its value in one small box).
bool near(Widget a, Widget b) {
  Widget up = a;
  for (int i = 0; i < 2 && up; ++i) {
    up = game::parent(up);
    Widget other = b;
    for (int j = 0; j < 2 && other; ++j) {
      other = game::parent(other);
      if (other == up) return true;
    }
  }
  return false;
}
}  // namespace

bool WindowRows::add_person(core::GraphBuilder& b, Widget portrait, Widget around, const std::string& caption,
                            Widget opinion_elsewhere, Widget press) {
  core::NodeVtablePtr vt = person(b, portrait, around, caption, opinion_elsewhere, press);
  if (!vt) return false;
  b.add_item(id(item_of(portrait)), vt);
  return true;
}

core::NodeVtablePtr WindowRows::person(core::GraphBuilder& b, Widget portrait, Widget around,
                                       const std::string& caption, Widget opinion_elsewhere, Widget press) {
  game::Item item = item_of(portrait);
  item.kind = game::Kind::Button;
  item.button = true;
  // Some portraits' tooltips start with the opinion ("+100", then the name): the name is the first other line. The
  // personality ("Balanced", the cooltip's `AI_personality`) is not a relation: one with no relation to read (a
  // stranger's grandfather) has it second.
  std::vector<std::string> lines;
  std::string tip_opinion;   // the opinion at the head of the tooltip, for a portrait that prints none beside it
  for (const core::TextLine& l : nodes_.tip_text_lines(item.key, portrait, frame_)) {
    if (core::is_opinion(l.text)) {
      if (lines.empty() && tip_opinion.empty()) tip_opinion = l.text;
      continue;
    }
    bool personality = false;
    for (const std::string& tag : l.tags)
      if (tag == "ck3access_personality") personality = true;   // game/gui.cpp, collect_texts
    if (personality) break;   // the relation, when there is one, comes before it
    lines.push_back(l.text);
  }
  // A tooltip that starts with what the person is here ("War Leader:", then the name): that is their caption.
  std::string tip_caption;
  if (lines.size() > 1 && ends_in_colon(lines[0])) {
    tip_caption = captions::without_colon(lines[0]);
    lines.erase(lines.begin());
  }
  if (lines.empty()) return nullptr;
  // The opinion printed by this portrait: in the largest box around it that holds no other portrait (a box that
  // holds several people holds their opinions too).
  // (`around` the portrait itself: nothing around it is theirs, as a war's side, where the box around the picture
  // holds the whole side)
  Widget own = portrait;
  for (Widget p = game::parent(portrait); p && p != around && around != portrait; p = game::parent(p)) {
    if (game::portraits_under(p).size() > 1) break;
    own = p;
  }
  if (around && own == portrait) own = around;
  // The person's own box (their title's coat of arms on the picture, their opinion, the skull) is theirs: read.
  if (game::portraits_under(own).size() <= 1) b.note_reference(own);
  std::string opinion;
  for (Widget t : game::texts_under(own)) {
    const std::string s = game::speakable(game::raw_text(t));
    if (core::is_opinion(s)) { opinion = s; break; }
  }
  // The spouse's or co-ruler's opinion sits in a box of its own beside the portrait (`secondary_widget`).
  if (opinion.empty() && opinion_elsewhere)
    for (Widget t : game::texts_under(opinion_elsewhere))
      if (const std::string s = game::speakable(game::raw_text(t)); core::is_opinion(s)) { opinion = s; break; }
  if (opinion.empty()) opinion = tip_opinion;
  core::NodeVtablePtr vt = row(item, lines[0]);
  if (press) {
    const game::Kept kept = game::keep(press);
    vt->on_activate = [kept] {
      if (const Widget p = game::still(kept); p && game::is_button(p) && !game::disabled(p)) game::click(p);
    };
  }
  vt->announcements.pop_back();   // not the whole tooltip: Space reads it
  vt->announcements[0].live = false;
  // (a tooltip that names their part here is not the character's own: what follows the name is how to click)
  const std::string relation = lines.size() > 1 && tip_caption.empty() ? lines[1] : std::string();
  if (!relation.empty()) vt->announcements.push_back(core::NodeAnnouncement{[relation] { return relation; }});
  const std::string said_caption = caption.empty() ? tip_caption : caption;
  if (!said_caption.empty() && relation.find(said_caption) == std::string::npos)
    vt->announcements.push_back(core::NodeAnnouncement{[said_caption] { return said_caption; }});
  if (!opinion.empty()) vt->announcements.push_back(core::NodeAnnouncement{[opinion] { return opinion; }});
  // The window's character's own opinion of their liege or host, under that portrait's caption (`liege_opinion`,
  // window_character.gui): read by its tooltip's first line, which says whose of whom, then the number. Only the
  // liege's or host's own portrait: the box nearest the opinion that holds a portrait holds this one alone. (Only
  // the liege's box has one: a box without it is no fault.)
  Widget liege_box = !caption.empty() ? Parts::optional(around, "liege_opinion") : nullptr;
  if (liege_box) {
    std::vector<Widget> near;
    for (Widget p = game::parent(liege_box); p && near.empty(); p = game::parent(p)) near = game::portraits_under(p);
    if (!(near.size() == 1 && near.front() == portrait)) liege_box = nullptr;
  }
  if (liege_box)
    for (Widget t : game::texts_under(liege_box)) {
      const std::string s = game::speakable(game::raw_text(t));
      if (!core::is_opinion(s)) continue;
      std::string said;
      for (Widget h = t; h && h != around && said.empty(); h = game::parent(h))
        said = nodes_.tip_line(game::path(surface_.widget, h), h, frame_);
      if (said.empty()) said = s;
      else {
        while (!said.empty() && (said.back() == ':' || said.back() == ' ')) said.pop_back();
        said += loc::current().punctuation().list + s;
      }
      vt->announcements.push_back(core::NodeAnnouncement{[said] { return said; }});
      break;
    }
  // Dead: the skull beside the portrait, whose tooltip says how and when ("Died of old age on ..."). Only the
  // boxes of some portraits carry one.
  if (const Widget dead = Parts::optional(own, "is_dead")) {
    const std::string how = nodes_.tip_line(game::path(surface_.widget, dead), dead, frame_);
    if (!how.empty()) vt->announcements.push_back(core::NodeAnnouncement{[how] { return how; }});
  }
  return vt;
}

namespace {
// Whether `w` is in a box, below `part`, that holds one portrait: that person's.
bool persons_box(Widget w, Widget part) {
  // only boxes inside the part: a part that is the text itself has none (an army's soldier count "0", read alone,
  // is not the opinion of the commander elsewhere in the window)
  if (w == part || !game::is_under(w, part)) return false;
  for (Widget p = game::parent(w); p && p != part; p = game::parent(p)) {
    const std::size_t n = game::portraits_under(p).size();
    if (n == 1) return true;
    if (n > 1) return false;
  }
  return false;
}

// Whether `w`, or a box around it below `part`, is read already in this render.
bool read_already(const core::GraphBuilder& b, Widget w, Widget part) {
  for (Widget p = w; p && p != part; p = game::parent(p)) {
    // a text's row is its words, not what the game hangs under it (the counts under "Hooks on You")
    if (p != w && game::is_text(p)) continue;
    if (b.references().count(p)) return true;
  }
  return false;
}
}  // namespace

Widget WindowRows::heading_of(Widget w, const std::vector<Widget>& siblings) {
  if (game::is_button(w)) return nullptr;
  const std::vector<Widget> texts = game::is_text(w) ? std::vector<Widget>{w} : game::texts_under(w);
  if (texts.size() != 1 || game::first_where(w, [](Widget k) { return game::is_button(k); })) return nullptr;
  const std::string s = game::speakable(game::raw_text(texts.front()));
  // short, and not a sentence ("You have no artifacts that can be enshrined here.") nor a line of effects, nor a value
  // after its name ("Earl Rögnvaldr II's Opinion: 0"); a text ending in a colon names only what follows it
  // ("Effects:"), so it is a row, not a heading over the rest
  if (s.empty() || s.size() > 60 || game::ends_sentence(s) || s.find(':') != std::string::npos ||
      s.find("\xEF\xBC\x9A") != std::string::npos)
    return nullptr;
  bool after = false;
  for (Widget o : siblings) {
    if (o == w) { after = true; continue; }
    if (after && !game::texts_under(o).empty()) return texts.front();
  }
  return nullptr;
}

void WindowRows::add_sectioned_part(core::GraphBuilder& b, Widget part, const Sections& hooks) {
  std::function<bool(Widget)> headed_below = [&](Widget w) {
    if (game::is_text(w) || game::is_button(w)) return false;
    const std::vector<Widget> kids = game::shown_children(w);
    for (Widget k : kids)
      if (heading_of(k, kids) || headed_below(k)) return true;
    return false;
  };
  const std::vector<Widget> kids = game::shown_children(part);
  bool headed = false;
  for (Widget k : kids) {
    if (hooks.read && hooks.read(b, k)) {
    } else if (const Widget t = heading_of(k, kids)) {
      if (headed) b.pop_context();
      headed = true;
      b.note_reference(t);
      b.set_region(core::Key(prefix_ + "heading:" + game::path(surface_.widget, t)));
      b.push_context(game::speakable(game::raw_text(t)));
    } else if (headed_below(k) || (hooks.holds && hooks.holds(k))) {
      add_sectioned_part(b, k, hooks);
    } else {
      add_part(b, k);
    }
  }
  if (headed) b.pop_context();
}

void WindowRows::add_headed_part(core::GraphBuilder& b, Widget part) {
  // the box that holds the headings: the parent of the first text whose later siblings hold a control
  auto is_heading = [](Widget t) {
    if (!game::is_text(t) || game::is_button(t) || !game::name(t).empty()) return false;
    bool after = false;
    for (Widget k : game::shown_children(game::parent(t))) {
      if (k == t) { after = true; continue; }
      if (after && game::first_where(k, [](Widget w) { return game::is_button(w); })) return true;
    }
    return false;
  };
  const Widget first = game::first_where(part, is_heading);
  if (!first) { add_part(b, part); return; }
  bool headed = false;
  for (Widget k : game::shown_children(game::parent(first))) {
    if (is_heading(k)) {
      if (headed) b.pop_context();
      const std::string said = game::speakable(game::raw_text(k));
      headed = !said.empty();
      b.note_reference(k);
      if (headed) {
        b.set_region(core::Key(prefix_ + "heading:" + game::path(surface_.widget, k)));
        b.push_context(said);
      }
      continue;
    }
    add_part(b, k);
  }
  if (headed) b.pop_context();
  b.set_region(core::Key());
  add_part(b, part);   // anything outside the headings' box
}


std::string WindowRows::named_number(Widget text, const std::string& number, Widget stop, Widget* from) {
  // the line with the number in it ("Diplomacy Perks Available: 0"; "Supply Limit: 3915" for "3.91K"), else the
  // line and the number
  const auto named = [&number](const std::string& line) {
    const bool shortened = number.ends_with("K") || number.ends_with("M");
    if (line.find(number) != std::string::npos || (shortened && has_digit(line))) return line;
    core::MessageBuilder m;
    m.list_item().fragment(line).list_item().fragment(number);
    return m.build();
  };
  // the tooltip of a small box around it (up to three levels: a county's size is in an icon in a box in the card)
  // that holds no other number, whose first line says what it counts ("Weak Hooks You Hold: 0")
  int depth = 0;
  for (Widget p = game::parent(text); p && p != stop && depth < 3; p = game::parent(p), depth++) {
    int numbers = 0;
    for (Widget t : game::texts_under(p)) numbers += core::is_number(game::speakable(game::raw_text(t))) ? 1 : 0;
    if (numbers > 1) break;
    const std::string line = nodes_.tip_line(game::path(surface_.widget, p), p, frame_);
    if (line.empty()) continue;
    if (from) *from = p;
    return named(line);
  }
  // else, in a box of the number and pictures only: the one picture with a tooltip (a puppet's group of
  // interactions: its count under its picture, a coloured backing picture behind)
  const Widget p = game::parent(text);
  if (!p || p == stop) return {};
  const std::vector<Widget> kids = game::shown_children(p);
  if (kids.size() < 2 || kids.size() > 4) return {};
  Widget picture = nullptr;
  std::string line;
  for (Widget k : kids) {
    if (k == text) continue;
    if (game::class_name(k) != "CPdxGuiIcon") return {};
    std::string tip = nodes_.tip_line(game::path(surface_.widget, k), k, frame_);
    if (tip.empty()) continue;
    if (picture) return {};   // two named pictures: which one the number counts is not known
    picture = k;
    line = std::move(tip);
  }
  if (!picture) return {};
  if (from) *from = picture;
  return named(line);
}

void WindowRows::add_part(core::GraphBuilder& b, Widget part, bool people_last) {
  if (!part) return;
  std::vector<game::Item> items = game::items(part);
  for (game::Item& it : items) it.key = game::path(surface_.widget, it.widget);
  std::vector<Widget> people;
  captions_said_.clear();
  std::string said_last;   // the last row's words
  bool last_was_button = false;   // and whether that row was a button's (a coat of arms) or a text's
  for (std::size_t i = 0; i < items.size(); ++i) {
    const game::Item& it = items[i];
    if (read_already(b, it.widget, part) || captions::is_caption(items, i)) continue;
    if (std::find(captions_said_.begin(), captions_said_.end(), it.widget) != captions_said_.end()) continue;
    // a person's opinion, printed beside their portrait: read with them
    if (!it.button && core::is_opinion(it.label) && persons_box(it.widget, part)) continue;
    if (game::is_portrait(it.widget) || game::is_coat_of_arms(it.widget)) {
      if (people_last) { people.push_back(it.widget); continue; }
      if (game::is_portrait(it.widget)) add_portrait(b, it.widget, part);
      else said_last = add_tip(b, it.widget), last_was_button = true;
      continue;
    }
    std::string label = nodes_.label(items, i, frame_);
    // a text that says what the row before it said (a title's name printed beside its coat of arms, "Earldom of
    // Thomond"): that row said it
    // (after a button's row only: the same words after a text's are another thing, each side's "3 Knights")
    if (!it.button && !said_last.empty() && label == said_last && last_was_button) {
      b.note_reference(it.widget);
      said_last.clear();
      continue;
    }
    RowExtras extras;
    // a text that ends in a colon, and a number after it ("Vassal Limit:" and "1/20"): one row, the number's
    // tooltip on it
    if (!it.button && i + 1 < items.size() && !items[i + 1].button && ends_in_colon(label) &&
        has_digit(items[i + 1].label) && !read_already(b, items[i + 1].widget, part)) {
      label += " " + items[i + 1].label;
      extras.tooltip_from = items[i + 1].widget;
      b.note_reference(items[i + 1].widget);
      add(b, it, label, extras);
      said_last = label;
      last_was_button = false;
      ++i;
      continue;
    }
    // a text with no tooltip, then a bare number that nothing names, close by in the tree ("War Score" over "0%",
    // "Unraised" over "480/480"): one row, "War Score, 0%"
    if (!it.button && i + 1 < items.size() && !items[i + 1].button && !label.empty() && !core::is_number(label) &&
        !core::is_fraction(label) && (core::is_number(items[i + 1].label) || core::is_fraction(items[i + 1].label)) &&
        !read_already(b, items[i + 1].widget, part) && near(it.widget, items[i + 1].widget) &&
        nodes_.tip_line(it.key, it.widget, frame_).empty() &&
        nodes_.tip_line(items[i + 1].key, items[i + 1].widget, frame_).empty() &&
        named_number(items[i + 1].widget, items[i + 1].label, part, nullptr).empty()) {
      core::MessageBuilder m;
      m.list_item().fragment(label).list_item().fragment(items[i + 1].label);
      label = m.build();
      b.note_reference(items[i + 1].widget);
      add(b, it, label, extras);
      said_last = label;
      last_was_button = false;
      ++i;
      continue;
    }
    // a bare number with no tooltip of its own ("0" beside a hook's picture, a route's capacity "20/38.8"): named by
    // a box around it
    if (!it.button && (core::is_number(label) || core::is_fraction(label)) &&
        nodes_.tip_line(game::path(surface_.widget, it.widget), it.widget, frame_).empty()) {
      Widget from = nullptr;
      if (std::string named = named_number(it.widget, label, part, &from); !named.empty()) {
        extras.tooltip_from = from;
        extras.named_from = nodes_.tip_line(game::path(surface_.widget, from), from, frame_);
        add(b, it, named, extras);
        said_last = named;
        last_was_button = false;
        continue;
      }
    }
    // a button whose words are only numbers (a holding's fort level and garrison): its tooltip's first line, then
    // each number as a box around it names it ("Castle Holding District, Fort Level: 2, Garrison: 208")
    if (it.button && !label.empty() && it.label == label) {
      const std::vector<Widget> texts = game::texts_under(it.widget);
      const bool numbers_only = !texts.empty() && std::all_of(texts.begin(), texts.end(), [](Widget t) {
        const std::string said = game::speakable(game::raw_text(t));
        return said.empty() || core::is_number(said);
      });
      const std::string tip = numbers_only ? nodes_.tip_line(it.key, it.widget, frame_) : std::string();
      if (!tip.empty()) {
        core::MessageBuilder m;
        m.list_item().fragment(tip);
        for (Widget t : texts) {
          const std::string number = game::speakable(game::raw_text(t));
          if (number.empty()) continue;
          const std::string named = named_number(t, number, it.widget, nullptr);
          m.list_item().fragment(named.empty() ? number : named);
        }
        label = m.build();
        extras.named_from = tip;
      }
    }
    // a button whose words end in a colon, then pictures that say what follows (a market's "Unmet Needs:" and an
    // icon per good): each picture's tooltip's first line after the colon
    if (it.button && ends_in_colon(label)) {
      const Widget button = it.widget;
      std::string named;
      // in the order they stand, the pictures after the last words (not the coat of arms before the name)
      for (Widget w : game::all_where(button, [this, button](Widget x) {
             if (x == button) return false;
             if (game::is_text(x)) return !game::speakable(game::raw_text(x)).empty();
             return !nodes_.tip_line(game::path(surface_.widget, x), x, frame_).empty();
           })) {
        if (game::is_text(w)) { named.clear(); continue; }
        const std::string line = nodes_.tip_line(game::path(surface_.widget, w), w, frame_);
        named += (named.empty() ? std::string(" ") : loc::current().punctuation().list) + line;
      }
      label += named;
    }
    // a button with nothing to say of its own may have its tooltip on a button inside it (a portrait's Change)
    if (label.empty() && it.button)
      if (const Widget holder = tooltip_holder(it.widget, 8); holder && holder != it.widget) {
        label = nodes_.tip_line(game::path(surface_.widget, holder), holder, frame_);
        extras.tooltip_from = holder;
        extras.named_from = label;
      }
    // a control with nothing to say of its own may be named by the tooltip of a box that holds it alone (the
    // intrigue window's "show all secrets" check box)
    if (label.empty() && it.kind != game::Kind::Text) {
      int depth = 0;
      for (Widget p = game::parent(it.widget); p && p != part && depth < 2; p = game::parent(p), depth++) {
        if (game::items(p).size() > 1) break;
        const std::string line = nodes_.tip_line(game::path(surface_.widget, p), p, frame_);
        if (line.empty()) continue;
        label = line;
        extras.tooltip_from = p;
        extras.named_from = line;
        break;
      }
    }
    add(b, it, label, extras);
    said_last = label;
    last_was_button = it.button;
  }
  for (Widget w : people) {
    if (read_already(b, w, part)) continue;
    if (game::is_portrait(w)) add_portrait(b, w, part, false);
    else add_tip(b, w);
  }
}

void WindowRows::add_portrait(core::GraphBuilder& b, Widget portrait, Widget part, bool captioned) {
  // the person's own box: the largest around the portrait, inside the part, that holds no other portrait; the first
  // words in it that are not their opinion name what they are here ("Sender", "Guardian")
  Widget own = portrait;
  for (Widget p = game::parent(portrait); p && p != part && game::portraits_under(p).size() <= 1; p = game::parent(p)) own = p;
  // An entry of a list to pick from: a button of its own beside the portrait, with the name on it, picks them.
  Widget press = nullptr;
  for (const game::Item& it : game::items(own))
    if (it.button && it.widget != portrait && !game::is_under(it.widget, portrait) && !game::is_portrait_or_coat(it.widget) &&
        !game::texts_under(it.widget).empty()) { press = it.widget; break; }
  // Else what the person is here: the one text of their box ("Sender", "Guardian"), when it has one.
  std::string caption;
  Widget caption_text = nullptr;
  int texts = 0;
  for (Widget t : game::texts_under(own)) {
    if (game::is_under(t, portrait) || (press && game::is_under(t, press))) continue;
    const std::string s = game::speakable(game::raw_text(t));
    if (s.empty() || core::is_opinion(s)) continue;
    caption = s;
    caption_text = t;
    texts++;
  }
  if (texts != 1 || press || !captioned) caption.clear(), caption_text = nullptr;
  if (add_person(b, portrait, own, caption, nullptr, press)) {
    // what the row said: the caption (not what is inside it: a change button), the entry's own button
    if (caption_text) captions_said_.push_back(caption_text);
    b.note_reference(press);
    return;
  }
  // nobody there (an empty slot to pick someone for): what it is, and the button that stands in the portrait's place
  for (const game::Item& it : game::items(own)) {
    if (read_already(b, it.widget, part)) continue;
    game::Item item = it;
    item.key = game::path(surface_.widget, it.widget);
    std::string label = nodes_.label(item, frame_);
    if (!caption.empty() && label != caption) label = label.empty() ? caption : label + loc::current().punctuation().list + caption;
    add(b, item, label);
    if (item.button) break;
  }
  b.note_reference(own);
}

bool WindowRows::add_card(core::GraphBuilder& b, Widget portrait, Widget card, const std::string& caption) {
  const Widget box = game::parent(portrait);
  const bool added = box && box != card && add_person(b, portrait, box, caption);
  if (added) {
    b.note_reference(portrait);
    for (Widget coat : game::all_where(box, [](Widget w) { return game::is_coat_of_arms(w); })) add_tip(b, coat);
    // their name printed on the card ("Master Condla of the Luimneach Company"): their row said it (a line of their
    // tooltip starts with it, the line going on with ", 34", never with a letter)
    const std::vector<std::string>& lines = nodes_.tip_lines(game::path(surface_.widget, portrait), portrait, frame_);
    for (Widget t : game::texts_under(card)) {
      const std::string s = game::speakable(game::raw_text(t));
      if (s.empty() || core::is_number(s)) continue;
      for (const std::string& who : lines) {
        if (!who.starts_with(s)) continue;
        const unsigned char next = who.size() > s.size() ? static_cast<unsigned char>(who[s.size()]) : 0;
        if (next == 0 || next == ',' || next == ' ' || next == '.' || next >= 0x80) b.note_reference(t);
        break;
      }
    }
    add_part(b, card);
  }
  return added;
}

void WindowRows::add_resource(core::GraphBuilder& b, Widget entry) {
  const std::vector<Widget> texts = game::texts_under(entry);
  if (texts.empty()) return;
  const Widget holder = tooltip_holder(entry, 12);
  std::string name;
  if (const Widget icon = game::first_where(entry, [](Widget w) { return game::class_name(w) == "CPdxGuiIcon" && !game::name(w).empty(); })) {
    std::string n = game::name(icon);
    for (const char* cut : {"icon_", "_icon"}) {
      const std::size_t at = n.find(cut);
      if (at != std::string::npos) n.erase(at, 5);
    }
    name = game::speakable(game::localize("game_concept_" + n));
  }
  const std::string first = holder ? nodes_.tip_line(game::path(surface_.widget, holder), holder, frame_) : std::string();
  if (name.empty()) name = first.substr(0, first.find(':'));
  core::MessageBuilder m;
  m.list_item().fragment(name);
  for (Widget t : texts) m.list_item().fragment(game::speakable(game::raw_text(t)));
  game::Item item = item_of(holder ? holder : texts.front());
  item.kind = game::is_button(item.widget) ? game::Kind::Button : game::Kind::Text;
  RowExtras extras;
  extras.named_from = first;
  add(b, item, m.build(), extras);
}

void WindowRows::add_choice(core::GraphBuilder& b, Widget button, Widget ring, Widget tip_from, const std::string& label,
                            const std::string& key) {
  namespace controls = core::controls;
  core::Screen& screen = nodes_.screen();
  auto chosen = [ring] { return ring && game::is_widget(ring) && !game::hidden(ring); };
  auto vt = controls::choice_option([label] { return label; }, chosen, [button] {
    if (game::is_widget(button) && !game::disabled(button)) game::click(button);
  });
  vt->announcements.push_back(controls::disabled_part([button] { return !game::is_widget(button) || !game::disabled(button); }));
  vt->on_tooltip = [&screen, tip_from] { ItemNodes::open_tooltip(screen, tip_from); };
  vt->announcements.push_back(controls::tooltip_part([tip_from, label] { return ItemNodes::tooltip_summary(tip_from, label); }));
  b.add_item(core::ControlId::referenced(button, core::Key(prefix_ + key)), vt);
}

void WindowRows::add_pick(core::GraphBuilder& b, Widget entry, std::function<Widget()> clicked,
                          std::function<Widget()> tip_from, const std::string& label, const std::string& key) {
  namespace controls = core::controls;
  core::Screen& screen = nodes_.screen();
  auto chosen = [entry] { return game::is_widget(entry) && game::pressed_in(entry).value_or(false); };
  auto vt = controls::choice_option([label] { return label; }, chosen, [clicked] {
    const Widget w = clicked();
    if (w && game::is_widget(w) && !game::disabled(w)) game::click(w);
  });
  vt->on_tooltip = [&screen, tip_from] { ItemNodes::open_tooltip(screen, tip_from()); };
  vt->announcements.push_back(
      controls::tooltip_part([tip_from, label] { return ItemNodes::tooltip_summary(tip_from(), label); }));
  b.add_item(core::ControlId::referenced(entry, core::Key(prefix_ + key)), vt);
}

}  // namespace ck3::app
