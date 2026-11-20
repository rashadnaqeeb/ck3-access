#pragma once
// The keys that work everywhere in a game, over any window and while typing where the user said so
// (docs/design-notes.md, "The in-game hub"; README.md lists them): the mod's own screens (Ctrl+A, Ctrl+M, Ctrl+R,
// Ctrl+W), the time (Shift+Space, Shift+1 to Shift+5, Shift+T), and Ctrl versions of the game's window keys that
// are bare letters (bare letters are the type-ahead's). Outside a game they do nothing and take nothing.
#include <string>

#include "core/input.h"

namespace ck3::app::ingame {

void register_actions(core::InputManager& m);
// Once per tick, before the input layer's: what the key layer keeps from the game and gives to it, for this frame.
// `typing`: one of the game's text fields is being typed into (only the mod's screen keys are kept then).
void update_keys(core::InputManager& m, bool in_game, bool typing);
// Once per tick, after the input layer's: says what a time key changed once the game has done it.
void tick();
// A chord as the player reads it ("Ctrl+Shift+M", "F1", "Alt+R"), in the game's language.
std::string key_text(const core::Chord& chord);
// Forget everything (the core is stopping).
void reset();

}  // namespace ck3::app::ingame
