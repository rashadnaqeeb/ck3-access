#pragma once
// The mod's own settings (the user, 2026-11-22): a file of its own beside the mod (`settings.json` in the install
// folder), read when first asked and written at every change, and the screen that changes it, tabbed after
// wotr-access's ModSettingsScreen (Map: each map's layout, core/map_fields.h, the items a place's row says after
// its name; UI: the role and position announcements). F12 opens it from anywhere; in a map's Tab-stop, on the Map
// tab at that map's items.
#include <string_view>

#include "core/input.h"
#include "core/map_fields.h"
#include "core/screen.h"

namespace ck3::app::mod_settings {

inline constexpr std::string_view kOpen = "mod.settings";   // F12: answered by the screen with focus, else the list

// A map context's layout, as the player left it (the defaults until then).
core::map_fields::Layout map_layout(std::string_view context);
// Kept, and saved to the file at once.
void set_map_layout(std::string_view context, const core::map_fields::Layout& layout);

// Whether the UI says a control's role ("button") and its position ("2 of 6"): `part` "role" or "position".
bool announces(std::string_view part);

// The settings over `from` (its deepest child), on their first tab, or on the Map tab at one map's items.
void open(core::Screen& from);
void open_map(core::Screen& from, std::string_view context);

// F12, and Shift+Up and Shift+Down moving an item of a layout.
void register_keys(core::InputManager& m);
// The settings are read again from the file when next asked (a new core).
void reset();

}  // namespace ck3::app::mod_settings
