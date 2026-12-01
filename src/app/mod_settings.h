#pragma once
// The mod's own settings (the user, 2026-11-22; rebuilt after wotr-access's on 2026-12-01): every setting declared
// once in a tree (core/settings.h) with its default, saved in `settings.json` in the player's own folder
// (platform::user_folder: an update replaces the install folder) at every change, and the screen that changes them,
// after wotr-access's ModSettingsScreen: the tabs (alphabetical), the chosen tab's settings, Reset this tab, Reset
// all. F12 opens it from anywhere, over everything, and closes it; in a map's Tab-stop it opens on the Map tab at
// that map's items.
//
// Tabs: Input (every action's keys, rebindable: wotr-access's bindings), Map (each map context's layout,
// core/map_fields.h: the items a place's row says after its name, on or off and in order), UI (whether every control
// says its role and its position).
#include <string>
#include <string_view>

#include "core/input.h"
#include "core/map_fields.h"
#include "core/screen.h"

namespace ck3::app::mod_settings {

inline constexpr std::string_view kOpen = "mod.settings";   // F12: answered by the screen with focus, else the list

// A map context's layout, as the player left it (the defaults until then).
const core::map_fields::Layout& map_layout(std::string_view context);
// Whether the UI says a control's role ("button") and its position ("2 of 6"): `part` "role" or "position".
bool announces(std::string_view part);

// Opens the settings on their first tab, or on the Map tab at one map's items; closes them.
void open();
void open_map(std::string_view context);
void close();

// The settings screen (registered once) and its keys: F12, and Shift+Up and Shift+Down moving an item of a layout.
void register_screen(core::ScreenManager& screens);
void register_keys(core::InputManager& m);
// Once every action is registered: the settings are made, the Input tab with every action's keys (their defaults as
// registered), and the file is read, so the keys a player chose apply from the start.
void init(core::InputManager& m);
// The settings are read again from the file when next asked (a new core).
void reset();

// For a snapshot and the replay: the screen's state ("" closed, else its tab, "map:army" opened on a map) and the
// settings as the file holds them; restore() puts both back, writing no file.
std::string state();
std::string file_text();
void restore(const std::string& state, const std::string& file_text);

}  // namespace ck3::app::mod_settings
