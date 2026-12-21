#pragma once
// A part of an in-game window read down its widget tree by its shapes, for a window whose .gui names almost nothing
// (the Faith window, the Culture window). The shapes (first found in the Faith window, 2026-12-20):
//  - a text that is the only text among its box's children, with a list after it, heads what follows in its box
//    (a context, and a region for Ctrl+Up and Ctrl+Down); a button with words before a list heads it too ("Main
//    Doctrines", which is also View All Doctrines);
//  - a list: a grid or a flow of alike children, each with words; an entry is one row, its words together (a label
//    ending in a colon joined to what follows: "Divergence: 37%"), its tooltip (on the entry's first widget that has
//    one, often the box: a tooltipwidget) on Space, Enter its button; an entry with a portrait is read down instead;
//  - a box of exactly two texts (and empty spacers) is one row ("Marriage Type, Monogamous"), unless each has a
//    tooltip of its own ("Knights: 4/4" and "Knight Effectiveness: 100%": two rows);
//  - a box whose only words are one text, with no button or one wordless button before the text, is one row with the
//    box's tooltip (a culture's pillar: an icon and its name, the tooltip on the box; its ethos: an icon button and
//    its name; not a name with Customize House after it); when that text is a bare number or fraction, it is named by the box's
//    own tooltip's first line ("Damage: 10"), else as WindowRows names one;
//  - a box a row already refers to (a header read first) is left alone;
//  - a heading's text with a text inside it ("Traditions" with "5/6"): that text is the region's first row;
//  - a row of wordless icons is read icon by icon by tooltip, under `icon_row_caption`'s words when it gives some;
//    beside a box's one text ending in a colon, under that text ("Terrain Effects:" over an icon per terrain);
//  - a portrait with one text beside it that is not on a button, nor read already (a window's header), is a person
//    under that text ("Head of Faith"); a portrait's own box is a person, unless the portrait names no one (an
//    activity's host beside its intents): then the box is read on;
//  - any other box of several texts is read as the window's rows read it (WindowRows::add_part).
// Call begin() at the top of each render, read() for each part, finish() after the last.
#include <functional>
#include <string>

#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "game/scan.h"

namespace ck3::app {

class TreeReader {
 public:
  TreeReader(WindowRows& rows, std::string prefix) : rows_(rows), prefix_(std::move(prefix)) {}

  // The words a row of wordless icons is read under (the Faith window's "Sins"), or none.
  std::function<std::string(game::Widget)> icon_row_caption;
  // A box whose words are said elsewhere (the words over those icon rows): its texts are noted, not read.
  std::function<bool(game::Widget)> said_elsewhere;
  // The model's own reading of a box, asked first of every box (true: it read it).
  std::function<bool(core::GraphBuilder&, game::Widget)> read_own;

  void begin() { heading_ = false; }
  void read(core::GraphBuilder& b, game::Widget box);
  // Closes the last heading's context.
  void finish(core::GraphBuilder& b);

 private:
  using Widget = game::Widget;
  bool heading(core::GraphBuilder& b, Widget w, const std::string& words);
  void icons(core::GraphBuilder& b, Widget box);
  // Whether the box holds exactly one text that could be the portrait's caption (none read already: a window's
  // header, read first, is not its host's caption).
  static bool holds_caption(const core::GraphBuilder& b, Widget box, Widget portrait);
  // A text with no tooltip, and beside it a box of only a bare number that nothing names: read as one row.
  bool joins_number(Widget text, Widget box);
  static bool icon_then_words(Widget box);
  void number(core::GraphBuilder& b, Widget box);
  void person(core::GraphBuilder& b, Widget box, Widget portrait);
  static bool is_icon_row(Widget box);
  // The box of icons beside the one text under `box` when that text ends in a colon; else null.
  static Widget captioned_icons(Widget box);
  static bool is_entry_list(Widget box);
  bool is_label_pair(Widget box);
  void entry(core::GraphBuilder& b, Widget k);

  WindowRows& rows_;
  std::string prefix_;
  bool heading_ = false;
};

}  // namespace ck3::app
