#pragma once
// The one speech chokepoint. Everything the mod says goes through speak(); nothing else touches Prism.
//
// One thread, the speech thread, loads Prism and makes every call into it (the sibling mods' lesson: a slow screen
// reader must not stall the game's frame, and Prism wants one caller). speak() only queues. A screen reader that
// ships its own Prism plugin is reached the way the sibling mods do it: every library in the install folder's
// prism-plugins/ is added to Prism's registry before it starts, and a plugin's backend outranks the built-in ones.
#include <functional>
#include <string>
#include <string_view>

namespace ck3::speech {

// Starts the speech thread. `dir` is the install folder holding the Prism library and prism-plugins/.
void start(const std::string& dir, std::function<void(const std::string&)> log);
// Queues a line. interrupt = cut off what is being said (focus moves and immediate key feedback only).
void speak(std::string_view text, bool interrupt);
// Muted: lines are recorded in the history but never reach the screen reader. A dev run starts muted (the person at
// the Mac is using their screen reader for something else while the game is driven in the background).
void set_muted(bool muted);
bool muted();
// Speaks even when muted: for the one command whose point is to be heard.
void speak_aloud(std::string_view text);
// Silences speech in progress and drops what is queued.
void silence();
// Ends the speech thread and shuts Prism down; waits up to two seconds. After it returns no Prism call is running.
void stop();
// "backend <name>" or why there is none, for the dev server.
std::string status();
// The lines spoken from index `since` on, each "index: text" (a leading ! marks an interrupting line), after a
// "cursor: N" line giving the index to ask from next time. This is how a change is verified without ears.
std::string history(unsigned long since);

}  // namespace ck3::speech
