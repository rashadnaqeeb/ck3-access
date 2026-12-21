#include "app/travel_options.h"

#include <string>
#include <vector>

#include "core/message_builder.h"
#include "game/gui.h"

namespace ck3::app::travel_options {

using game::Widget;

bool slot(WindowRows& rows, core::GraphBuilder& b, Widget box) {
  const std::vector<Widget> kids = game::shown_children(box);
  if (kids.size() != 2 || !game::is_button(kids[0]) || !game::is_text(kids[1])) return false;
  for (Widget t : game::texts_under(kids[0]))
    if (!game::speakable(game::raw_text(t)).empty()) return false;
  const std::string caption = game::speakable(game::raw_text(kids[1]));
  if (caption.empty()) return false;
  rows.add(b, rows.item_of(kids[0]), caption);
  b.note_reference(box);
  return true;
}

bool chosen(WindowRows& rows, core::GraphBuilder& b, Widget box) {
  std::vector<Widget> buttons;
  core::MessageBuilder m;
  bool words = false;
  for (Widget k : game::shown_children(box)) {
    if (game::is_button(k)) { buttons.push_back(k); continue; }
    if (!game::is_text(k)) return false;
    if (const std::string s = game::speakable(game::raw_text(k)); !s.empty()) {
      m.list_item().fragment(s);
      words = true;
    }
  }
  if (!words || buttons.size() != 2) return false;
  RowExtras extras;
  extras.tooltip_from = rows.tooltip_holder(box, 40);
  rows.add(b, rows.item_of(buttons[0]), m.build(), extras);
  const Widget holder = rows.tooltip_holder(buttons[1], 8);
  const std::string remove =
      holder ? rows.nodes().tip_line(game::path(rows.surface().widget, holder), holder, rows.frame()) : "";
  if (!remove.empty()) rows.add(b, rows.item_of(buttons[1]), remove);
  else rows.add_part(b, buttons[1]);
  b.note_reference(box);
  return true;
}

}  // namespace ck3::app::travel_options
