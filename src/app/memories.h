#pragma once
// A character's memories (`memories_window` in the `top` layer; game/gui/window_memories.gui), opened by the
// character window's Memories button, as ONE Tab-stop (the user, 2026-11-20): the text, the character and the sort
// order; then the memories, a region named by the window's title ("Your Memories"), each memory one row; then copy,
// pin and close. While the character window is open the stop is one of its own (character_window.cpp); a memories
// window left open without it is a screen of its own with that one stop (memories.cpp).
#include <optional>
#include <string>

#include "app/item_nodes.h"
#include "app/modelled_screen.h"
#include "core/control_id.h"
#include "core/graph_builder.h"
#include "game/scan.h"

namespace ck3::app {

class MemoriesPart {
 public:
  explicit MemoriesPart(core::Screen& screen) : nodes_(screen) {}
  // The window, when it shows.
  static game::Surface surface();
  // Its title ("Your Memories", "Diarmait Briain's Memories"); empty when it is not showing.
  static std::string title(const game::Surface& s);
  // The stop `stop` from the window `s`. False when the window is not one this reads (no list in it).
  // `start_on_first`: a screen of its own, which starts on the first memory.
  // What it finds missing is `parts`' (the modelled screen it is a part of).
  bool build(core::GraphBuilder& b, const game::Surface& s, const std::string& stop, Parts& parts,
             bool start_on_first = false);
  // Focus goes to the first memory in the next build; `quietly`, without a word (a move another one follows).
  void land_on_first(bool quietly = false) { land_ = true; land_quietly_ = quietly; }
  // The row of the window's Close button in the last build, if it had one.
  const std::optional<core::ControlId>& close_row() const { return close_row_; }

 private:
  void add(core::GraphBuilder& b, const game::Item& item, const std::string& label, const RowExtras& extras = {},
           const std::string& prefix = "mem:");
  void add_sort(core::GraphBuilder& b, const game::Item& item);
  void add_portrait(core::GraphBuilder& b, const game::Item& item);
  void add_text(core::GraphBuilder& b, game::Widget t);

  ItemNodes nodes_;
  game::Surface surface_;
  int frame_ = 0;
  bool land_ = false, land_quietly_ = false;
  std::optional<core::ControlId> close_row_;
};

}  // namespace ck3::app
