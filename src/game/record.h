#pragma once
// The game's answers, recorded for a snapshot (app/snapshot.h). A snapshot holds the widget tree, which says
// everything the widgets themselves show; what the game answers only when asked (a widget's tooltip, a text of a
// localization key, an expression evaluated for a character, the data behind a list) is recorded here as the mod
// asks it, between `start` and `stop`, and written with the tree. The replay (tests/replay) answers from it.
//
// A function of src/game that answers from more than the tree returns through `kept`; nothing else changes in it.
// Recording is off unless a snapshot is being taken, and then costs a map insertion per answer.
#include <string>
#include <string_view>
#include <vector>

#include "core/json.h"
#include "game/answers_json.h"

namespace ck3::game::record {

bool on();
// Starts a recording: every answer kept from now on, until stop(). It also starts a new generation (below).
void start();
void stop();
// Bumped by each start(). A cache of the game's answers (a tooltip line kept for two seconds) treats what it kept
// under another generation as stale, so the first render after start() asks the game everything again and the
// recording holds every answer that render needed.
int generation();

// One answer of the game: the function (`gui.tooltip`), the object it was asked about (a widget, a character, or
// null), the argument as text, and the result.
struct Answer {
  std::string fn;
  const void* about = nullptr;
  std::string arg;
  core::Json result;
};
void answer(std::string_view fn, const void* about, std::string arg, core::Json result);
// What was recorded, the last answer for each question, in the order first asked.
std::vector<Answer> answers();

// `value`, recorded as the answer of `fn` about `about` for `arg` while recording is on.
template <class T>
T kept(std::string_view fn, const void* about, std::string_view arg, T value) {
  if (on()) answer(fn, about, std::string(arg), answers::to_json(value));
  return value;
}

}  // namespace ck3::game::record
