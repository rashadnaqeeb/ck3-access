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
bool command(const std::string& name, const std::string& arg, void* sink);

}  // namespace ck3::app
