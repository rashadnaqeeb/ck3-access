#pragma once
// A snapshot of what the game shows, for the replay (tests/replay, tools/replay.py): the whole widget tree with
// everything the widgets carry, the game's answers the mod asked for while the snapshot was taken (game/record.h),
// and the mod's own reading of the screen at that moment. The replay serves the tree and the answers to the real
// screens of src/app with no game running, and reads the screen again: the two readings must be the same, and
// from then on a change to the code shows in the replay's reading without the game, against a state of the game
// that never moves on (no child born, no day passed).
//
// Taken in two steps from the dev server: `core snapshot begin` starts recording (and makes every cache of the
// game's answers stale, so the next render asks the game everything it needs), and `core snapshot write NAME`,
// once the mod has run a few ticks since, reads the screen, writes <install folder>/snapshots/NAME.json and stops.
// A snapshot holds the game's text and this machine's saves: it never goes into the repo.
#include <string>
#include <vector>

namespace ck3::app::snapshot {

// What the app knows that the game does not: the mod's own state when the snapshot is taken.
struct ModState {
  std::string reading;                  // the navigator's dump with contexts (`core nav contexts`)
  std::vector<std::string> screens;     // the screen stack's keys, bottom to top
  std::string current;                  // the focused screen's key
  std::string focused_row;              // the focused row's structural key
  std::vector<std::string> mod_screens; // the mod's own screens that are open (Ctrl+A ...)
  std::string language;                 // the mod's language
  std::string map_place;                // where the hub's Map stop stands (app/map_view.h)
  std::string settings_screen;          // the mod settings' screen: "" closed, else its tab (app/mod_settings.h)
  std::string settings;                 // the mod's settings as their file holds them
};

void begin();
bool recording();
// Writes the snapshot to `path`. Empty on success, else why not.
std::string write(const std::string& path, const ModState& mod);

}  // namespace ck3::app::snapshot
