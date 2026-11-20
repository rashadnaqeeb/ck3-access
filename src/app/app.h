#pragma once
// The mod's running state: the screens, the navigator, the input actions, and the order they run in each frame.
// Created in ck3a_start, destroyed in ck3a_stop; nothing here outlives a core load.
#include <string>

#include "core/control_id.h"

struct Services;

namespace ck3::app {

void start(const Services* sv);
void tick();
void stop();
// Dev-server commands that need the app (key, type, nav, screens). False = not one of them.
// A line in the loader's log, from anywhere in the app ("screen settings: the model does not fit ...").
void log_line(const std::string& line);
// Focus moves to this row of the current screen, read as any move is (a screen's own keys: an event's numbers).
void focus_row(const core::ControlId& id);
// The Tab-stop focus is in on the current screen, if any.
std::optional<core::Key> focused_stop();
// The row focus is on in the current screen, if any.
std::optional<core::ControlId> focused_row();
// Focus moves to this row without a word (a row about to be left, while the parts around it change).
void place_focus(const core::ControlId& id);
// Focus moves to this Tab-stop of the current screen (where it would land), read as any move is.
void focus_stop(const core::Key& stop);
bool command(const std::string& name, const std::string& arg, void* sink);

}  // namespace ck3::app
