#pragma once
// The stand-in game of the replay: a snapshot of the game's interface (app/snapshot.h) served through the same
// functions src/game declares (gui.h, character_list.h, text.h, rules.h, hud.h's session part, toasts.h, memories.h,
// frontend.h, audio.h, keys.h), so the real screens of src/app run against it with no game. What the game shows is
// the snapshot's widget tree; what it answers is what it answered while the snapshot was taken (game/record.h).
//
// Nothing here changes the tree: a click or a key handed to the game is written down (calls()) and does nothing,
// because the game is not there to act on it. A question the snapshot holds no answer to is written down too
// (missing()); its answer is empty, and a text answer says that it is missing, so a reading that needed it shows
// where.
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "core/json.h"

namespace ck3::replay {

struct FakeWidget {
  int id = 0;
  std::string cls, name, text;
  std::string kinds;   // the snapshot's letters: t text, b button, w window, c check box, s slider, a scroll area,
                       // d dropdown, e text field, g grid
  bool hidden = false, disabled = false, mouse_through = false, checked = false, expanded = false;
  float slider[4] = {0, 0, 0, 0};
  int selected = 0, caret = 0, grid_columns = 0;
  std::optional<bool> pressed_in;
  std::optional<int> frame;
  struct Slot { int column, row, widget; };
  std::vector<Slot> grid_items;
  FakeWidget* parent = nullptr;
  std::vector<FakeWidget*> children;
  bool is(char kind) const { return kinds.find(kind) != std::string::npos; }
};

struct World {
  std::vector<std::unique_ptr<FakeWidget>> widgets;
  std::unordered_set<const FakeWidget*> all;
  FakeWidget* focused = nullptr;
  int frame = 0;
  // the answers, by "fn|about|arg" (about: "w<id>", "c<character id>" or empty)
  std::map<std::string, core::Json> answers;
  std::vector<std::string> calls, missing;
  core::Json mod;          // the snapshot's record of the mod's own state
  std::string reading;     // the mod's reading of the screen when the snapshot was taken
  std::map<std::uint32_t, std::unique_ptr<std::uint32_t>> characters;   // a stand-in object per character id
};

World& world();
// Reads a snapshot; false with `error` when it cannot.
bool load(const std::string& path, std::string& error);
// Another mod's change to the game's interface, made to the loaded snapshot (the user, 2026-12-01: a minor change by
// a mod must cost a row, not the window). `spec`, steps separated by commas, each
// on every widget of NAME (the first only for add), or of "WINDOW/NAME": those under the first WINDOW:
//   rename:NAME:NEW     the widget is renamed (a patch or a mod renamed a part)
//   remove:NAME         the widget and what is under it are gone
//   add:PARENT:TEXT     a button with the text TEXT is added as PARENT's last child (a mod added a button)
// False, with `error`, for a step that names no widget.
bool mutate(const std::string& spec, std::string& error);
// A widget's place in the tree as names (or class#index where it has none), for the calls' log.
std::string path_of(const void* widget);

}  // namespace ck3::replay
