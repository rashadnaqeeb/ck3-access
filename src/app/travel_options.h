#pragma once
// A travel plan's options, as the travel planner shows them (game/gui/window_travel_planner.gui), in its own window
// (travel_planner.cpp) and inside the activity planner's options page (title_pick_windows.cpp). For a TreeReader's
// read_own: each returns true when it read the box.
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "game/scan.h"

namespace ck3::app::travel_options {

// A travel option's slot: a button with no words of its own and its caption beside it ("Select Travel Option", or
// the option chosen): one row, the caption the button's name.
bool slot(WindowRows& rows, core::GraphBuilder& b, game::Widget box);

// A chosen travel option: its picture's button, its name and cost, and a button with no words that removes it. Two
// rows: the option ("Make Haste, No Cost"; Enter the picture's button, which opens the options again; Space the
// option's tooltip), then the remove button by its tooltip.
bool chosen(WindowRows& rows, core::GraphBuilder& b, game::Widget box);

}  // namespace ck3::app::travel_options
