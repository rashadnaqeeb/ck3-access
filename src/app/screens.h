#pragma once
// The modelled screens. Each one claims its surface from the generic fallback (surface_screen.h) and registers
// itself. One .cpp per window; add the new screen to register_screens() in the file that defines it or here.
#include "core/screen.h"

namespace ck3::app {

void register_screens(core::ScreenManager& screens);

}  // namespace ck3::app
