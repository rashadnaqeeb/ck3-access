#include "app/window_rows.h"

#include <vector>

#include "core/game_text.h"
#include "core/loc.h"
#include "core/message_builder.h"

namespace ck3::app {

using game::Widget;

void WindowRows::add(core::GraphBuilder& b, const game::Item& item, const std::string& label, const RowExtras& extras) {
  if (!label.empty()) b.add_item(id(item), row(item, label, extras));
}

Widget WindowRows::tooltip_holder(Widget w, std::size_t limit) {
  std::vector<Widget> look{w};
  for (std::size_t i = 0; i < look.size() && i < limit; ++i) {
    if (!nodes_.tip_line(game::path(surface_.widget, look[i]), look[i], frame_).empty()) return look[i];
    for (Widget k : game::shown_children(look[i])) look.push_back(k);
  }
  return nullptr;
}

void WindowRows::add_tip(core::GraphBuilder& b, Widget w) {
  if (const Widget holder = tooltip_holder(w, 16)) w = holder;
  game::Item item = item_of(w);
  const std::string first = nodes_.tip_line(item.key, w, frame_);
  RowExtras extras;
  extras.named_from = first;
  add(b, item, first, extras);
}

void WindowRows::add_person(core::GraphBuilder& b, Widget portrait, Widget around, const std::string& caption,
                            Widget opinion_elsewhere) {
  game::Item item = item_of(portrait);
  item.kind = game::Kind::Button;
  item.button = true;
  // Some portraits' tooltips start with the opinion ("+100", then the name): the name is the first other line. The
  // personality ("Balanced", the cooltip's `AI_personality`) is not a relation: one with no relation to read (a
  // stranger's grandfather) has it second.
  std::vector<std::string> lines;
  for (const core::TextLine& l : nodes_.tip_text_lines(item.key, portrait, frame_)) {
    if (core::is_opinion(l.text)) continue;
    bool personality = false;
    for (const std::string& tag : l.tags)
      if (tag == "ck3access_personality") personality = true;   // game/gui.cpp, collect_texts
    if (personality) break;   // the relation, when there is one, comes before it
    lines.push_back(l.text);
  }
  if (lines.empty()) return;
  // The opinion printed by this portrait: in the largest box around it that holds no other portrait (a box that
  // holds several people holds their opinions too).
  Widget own = portrait;
  for (Widget p = game::parent(portrait); p && p != around; p = game::parent(p)) {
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
  core::NodeVtablePtr vt = row(item, lines[0]);
  vt->announcements.pop_back();   // not the whole tooltip: Space reads it
  vt->announcements[0].live = false;
  const std::string relation = lines.size() > 1 ? lines[1] : std::string();
  if (!relation.empty()) vt->announcements.push_back(core::NodeAnnouncement{[relation] { return relation; }});
  if (!caption.empty() && relation.find(caption) == std::string::npos)
    vt->announcements.push_back(core::NodeAnnouncement{[caption] { return caption; }});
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
  b.add_item(id(item), vt);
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

}  // namespace ck3::app
