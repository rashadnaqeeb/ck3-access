#pragma once
// The keyboard, through the game's own SDL. The mod installs one SDL event filter: every key event reaches it before
// the game sees it, is recorded for the mod's input layer, and is dropped when the mod owns the keyboard. Nothing is
// synthesized on the real desktop; a key the mod wants the game to have is pushed into the game's own SDL queue.
// The game installs no event filter of its own (seen live 2026-11-18); if one appears, ours calls it.
#include <string>
#include "core/input.h"

struct Services;

namespace ck3::game::keys {

// SDL scancodes of the keys the mod binds by default.
enum Scancode : int {
  A = 4, C = 6, M = 16, Q = 20, R = 21, S = 22, T = 23, V = 25, W = 26, Z = 29, Digit1 = 30, Digit0 = 39, Return = 40, Escape = 41, Backspace = 42, Tab = 43, Space = 44, Comma = 54,
  F1 = 58, Home = 74, PageUp = 75, Delete = 76, End = 77, PageDown = 78, Right = 79, Left = 80, Down = 81, Up = 82, KeypadEnter = 88,
  LeftCtrl = 224, LeftShift = 225, LeftAlt = 226, LeftGui = 227, RightCtrl = 228, RightShift = 229, RightAlt = 230,
  RightGui = 231,
};

bool install(const Services* sv, std::string* error);
// Puts the previous filter back. Must run before the core is unloaded: the filter is code in this library.
void remove();

// Whether the mod takes key events away from the game (true while the focused screen owns the keyboard).
void set_owner(bool mod_owns);
// While the mod owns the keyboard: let what is typed through to the game all the same, because one of the game's
// text fields is being typed into. Escape, Enter and Tab stay the mod's (they end the typing); every other key and
// all text reach both.
void set_text_entry(bool on);
// Chords the mod keeps from the game WHOEVER HAS THE KEYBOARD: also while the focused screen leaves the keys to the
// game and while one of the game's text fields is typed into (the mod's own screens, Ctrl+A ...). Set by the app
// from the actions live this frame.
void set_reserved(std::vector<core::Chord> chords);
// In a game: F1 to F12 (with any modifiers) and every key with Alt go to the game even while the mod owns the
// keyboard: the game's own window keys (F1 the character, Alt+R the faith ...), which no mod key uses.
void set_game_keys(bool on);
// Once per tick, first: what happened since the last tick becomes this frame's state.
void begin_frame();
// Its ctrl() is Ctrl, on the Mac too, where Command also counts as Ctrl with the arrows (and only with them: Command
// with another key is other(), which matches no chord).
const core::KeySource& source();
// Text typed this frame (UTF-16), for type-ahead.
const std::u16string& typed();
bool escape_pressed();
// Whether any key went down this frame.
bool any_pressed();

// Gives the GAME a key press and release the mod decided not to keep (Escape on a window the mod does not model).
// It goes through SDL's queue: a shortcut other than Escape, F1 to F12 and the modified keys then fires only while
// no text field has the keyboard. For a shortcut, give_shortcut.
void pass_to_game(int scancode);
// CALLS THE ENGINE: the game's keyboard shortcut for this key, run at once (game::run_shortcut), then the key's
// release given to the game (the game re-arms pause on Space's release). `modifiers`: 1 Shift, 2 Ctrl, 4 Alt,
// 8 Cmd. Whether a shortcut took it. Main thread.
bool give_shortcut(int scancode, unsigned modifiers);
// SDL's key code for a scancode, on a US layout ('a' for A; the scancode with SDL's bit 30 for keys with no
// character).
int key_code(int scancode);
// DEV ONLY: a press and release as if typed, through SDL's queue and our own filter, with the game unfocused.
// `cmd` is the Mac's Command key (SDL's GUI modifier).
bool push(int scancode, bool ctrl, bool shift, bool alt, bool cmd = false);
// DEV ONLY: text as if typed.
bool push_text(const std::string& utf8);
// A scancode by name ("up", "enter", "a"...), or -1.
int by_name(const std::string& name);
// A key's name as the player hears it ("A", "F12", "Page Up", the locale's input table); empty for a key the mod
// has no name for, which the key settings will not bind.
std::string spoken_name(int scancode);

}  // namespace ck3::game::keys
