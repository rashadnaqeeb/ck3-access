#pragma once
// The modelled screens. Each one claims its surface from the generic fallback (surface_screen.h) and registers
// itself. One .cpp per window, each with its own register function, all called from register_screens().
#include "core/screen.h"

namespace ck3::app {

void register_screens(core::ScreenManager& screens);   // every modelled screen (screens.cpp)

void register_main_menu(core::ScreenManager& screens);   // main_menu.cpp
void register_settings(core::ScreenManager& screens);    // settings.cpp

}  // namespace ck3::app
