#pragma once
// Typing into one of the game's own text fields. After wotr-access's TextEntry (src/UI/TextEntry.cs): the mod does
// not edit the text itself. It gives the game's field the keyboard focus, lets what is typed through to the game,
// so the game handles the caret, selection, the clipboard and input methods as it always does, and only reads the
// field back each frame to say what changed. Enter ends the typing and is given to the field (some fields act on
// it); Escape and Tab end it without that. Nothing is saved or discarded by ending: the field keeps what was
// typed, as it does when a mouse user clicks away.
#include <string>
#include "core/screen.h"
#include "game/scan.h"

namespace ck3::app::text_entry {

// CALLS THE ENGINE: starts typing into the text field at `key` under `surface`, as a child screen of `screen`.
// `label` is the field's name, for the line that says typing has begun.
void begin(core::Screen& screen, const game::Surface& surface, std::string key, std::string label);
// Forget everything (the core is stopping): the keyboard goes back to how it was.
void reset();

}  // namespace ck3::app::text_entry
