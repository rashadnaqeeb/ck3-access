#pragma once
// The in-game main screen as the game keeps it: whether a game is being played, its date, speed and pause. Read from
// the HUD's widgets and the game's own datafunctions (game/binding.h, Session); docs/game-facts.md, "The in-game main
// screen". Game thread only; nothing is kept across frames.
#include <optional>
#include <string>

namespace ck3::game::hud {

// Whether a game is being played. The engine's answer (session_in_game) where this build's binding can ask it: an
// interface mod cannot change it. Else the HUD's top bar existing (shown or not: a full-screen window covers it and
// it stays). False at the front end.
bool in_game();
// The engine's answer alone: GetCurrentIngameInterfaceHandlerIfIngame() is not null (game/binding.h, Toasts).
// nullopt when this build's binding cannot ask.
std::optional<bool> session_in_game();
// The HUD can be read: it has filled in its date (a loaded game's HUD shows for a moment before its texts are filled
// in), or it has no date text at all (an interface mod renamed it: there is nothing to wait for, and what the HUD
// lacks is reported by what reads it).
bool ready();
// The HUD is on screen: each of its bars that exists (the top bar, the bottom bar, the date's) is showing; a
// full-screen view hides them. A bar an interface mod renamed does not count, and with none left it is taken as shown.
bool shown();
// The date as the HUD shows it ("21st of January, 1067 AD"); empty when it is not there.
std::string date();
// The game speed, 1 (slowest) to 5 (fastest); 0 when it cannot be read.
int speed();
// The game's own name for a speed ("Normal": CURRENT_SPEED_TEXT_<n>, as the HUD's speed tooltip says it).
std::string speed_name(int speed);
// The game's word for paused by the player ("Paused": PAUSED_BY_PLAYER, the text the HUD shows).
std::string paused_word();
// CALLS THE ENGINE (a tooltip): why an event paused the game, as the date's tooltip says it ("Paused by Event:
// ..."); empty when that is not so or it cannot be read.
std::string event_pause_reason();
// Who paused the game. Empty when this build's binding cannot ask.
std::optional<bool> manually_paused();
std::optional<bool> paused_by_event();

}  // namespace ck3::game::hud
