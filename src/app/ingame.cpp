#include "app/ingame.h"

#include <string>

#include "app/item_nodes.h"
#include "app/mod_screen.h"
#include "app/speech.h"
#include "core/loc.h"
#include "core/message_builder.h"
#include "game/hud.h"
#include "game/keys.h"

namespace ck3::app::ingame {
namespace {

namespace keys = game::keys;
using core::InputCategory;

// A time key was given to the game: what to say once the game has acted on it. Waits for the change itself; a key
// pressed meanwhile ends the wait (the game refused: a multiplayer game's host has the speed).
struct Pending {
  enum Kind { None, Pause, Speed } kind = None;
  bool was_paused = false;
  int speed = 0;
  bool armed = false;   // set on the frame of the key; any later key press ends the wait
};
Pending g_pending;
std::vector<core::Chord> g_reserved;

bool paused() { return game::hud::manually_paused().value_or(false); }

void say(const std::string& text) {
  if (!text.empty()) speech::speak(text, true);
}

void read_time() {
  core::MessageBuilder b;
  b.list_item().fragment(game::hud::date());
  b.list_item().fragment(game::hud::speed_name(game::hud::speed()));
  // "Paused by Event: " with nothing after it for an event with no title (a letter): the colon goes.
  if (game::hud::paused_by_event().value_or(false))
    b.list_item().fragment(captions::without_colon(game::hud::event_pause_reason()));
  else if (paused()) b.list_item().fragment(game::hud::paused_word());
  say(b.build());
}

void toggle_pause() {
  if (!game::hud::manually_paused()) { keys::give_shortcut(keys::Space, 0); return; }
  g_pending = {Pending::Pause, paused(), 0, false};
  keys::give_shortcut(keys::Space, 0);
}

void set_speed(int speed) {
  keys::give_shortcut(keys::Digit1 + speed - 1, 0);
  if (game::hud::speed() == speed) { say(game::hud::speed_name(speed)); return; }   // already so: nothing will change
  g_pending = {Pending::Speed, false, speed, false};
}

// In a game only: the actions fire everywhere, and the key layer keeps their chords from the game only in a game.
template <class F>
auto in_game(F f) {
  return [f] { if (game::hud::in_game()) f(); };
}

}  // namespace

void register_actions(core::InputManager& m) {
  // The mod's screens: kept even while a game text field is typed into.
  struct Screen { const char* id; const char* screen; int key; };
  static const Screen kScreens[] = {
      {"screen.alerts", "mod.alerts", keys::A},
      {"screen.messages", "mod.messages", keys::M},
      {"screen.resources", "mod.resources", keys::R},
      {"screen.in_progress", "mod.in_progress", keys::W},
  };
  for (const Screen& s : kScreens) {
    const std::string screen = s.screen;
    m.register_action(s.id, {}, InputCategory::Global, in_game([screen] { mod_screens::toggle(screen); }))
        .bind(s.key, true);
  }
  // The time.
  m.register_action("time.pause", {}, InputCategory::InGame, in_game(toggle_pause)).bind(keys::Space, false, true);
  for (int n = 1; n <= 5; n++)
    m.register_action("time.speed_" + std::to_string(n), {}, InputCategory::InGame, in_game([n] { set_speed(n); }))
        .bind(keys::Digit1 + n - 1, false, true);
  m.register_action("time.read", {}, InputCategory::InGame, in_game(read_time)).bind(keys::T, false, true);
  // The game's window keys that are bare letters (gui/shortcuts.shortcuts), with Ctrl. The rest (F1 to F10,
  // Shift+F1, Shift+F2, Alt+...) reach the game as they are (keys::set_game_keys).
  struct Window { const char* id; int key; bool shift; int game_key; };
  static const Window kWindows[] = {
      {"window.find_character", keys::C, false, keys::C},     // character_finder = "C"
      {"window.find_title", keys::V, false, keys::V},         // find_title_shortcut = "V"
      {"window.outliner", keys::Q, false, keys::Q},           // outliner = "q"
      {"window.message_settings", keys::M, true, keys::M},    // message_settings = "m" (Ctrl+M is the Messages screen)
      {"window.situations", keys::Digit0, false, keys::Digit0},   // situations = "0"
      {"window.constructions", keys::Comma, false, keys::Comma},  // build_queue = "comma"
  };
  for (const Window& w : kWindows) {
    const int game_key = w.game_key;
    m.register_action(w.id, {}, InputCategory::InGame, in_game([game_key] { keys::give_shortcut(game_key, 0); }))
        .bind(w.key, true, w.shift);
  }
}

void update_keys(core::InputManager& m, bool in_game, bool typing) {
  keys::set_game_keys(in_game);
  std::vector<core::Chord> reserved;
  if (in_game)
    for (const auto& a : m.actions())
      if (a->category() == InputCategory::Global || (a->category() == InputCategory::InGame && !typing))
        reserved.insert(reserved.end(), a->bindings().begin(), a->bindings().end());
  if (reserved != g_reserved) {
    g_reserved = reserved;
    keys::set_reserved(std::move(reserved));
  }
}

void tick() {
  if (g_pending.kind == Pending::None) return;
  if (!game::hud::in_game() || (g_pending.armed && keys::any_pressed())) { g_pending = {}; return; }
  g_pending.armed = true;
  if (g_pending.kind == Pending::Pause && paused() != g_pending.was_paused) {
    say(paused() ? game::hud::paused_word() : loc::text("time.unpaused"));
    g_pending = {};
  } else if (g_pending.kind == Pending::Speed && game::hud::speed() == g_pending.speed) {
    say(game::hud::speed_name(g_pending.speed));
    g_pending = {};
  }
}

std::string key_text(const core::Chord& chord) {
  return chord.display([](int code) -> std::string {
    if (code >= keys::A && code <= keys::Z) return std::string(1, static_cast<char>('A' + (code - keys::A)));
    if (code >= keys::Digit1 && code < keys::Digit0) return std::string(1, static_cast<char>('1' + (code - keys::Digit1)));
    if (code == keys::Digit0) return "0";
    if (code >= keys::F1 && code < keys::F1 + 12) return "F" + std::to_string(code - keys::F1 + 1);
    if (code == keys::Comma) return loc::current().get("input", "key.comma");
    if (code == keys::Space) return loc::current().get("input", "key.space");
    return std::to_string(code);
  });
}

void reset() {
  g_pending = {};
  g_reserved.clear();
}

}  // namespace ck3::app::ingame
