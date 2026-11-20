#include "game/hud.h"

#include "core/game_text.h"
#include "game/binding.h"
#include "game/gui.h"
#include "game/scan.h"

namespace ck3::game::hud {
namespace {

// A child of the root (a layer) by name, then a child of that by name: two short lists, no deep walk.
Widget layer_child(std::string_view layer, std::string_view child) {
  const Widget r = root();
  if (!r) return nullptr;
  for (Widget l : children(r)) {
    if (name(l) != layer) continue;
    for (Widget c : children(l))
      if (name(c) == child) return c;
  }
  return nullptr;
}

}  // namespace

bool in_game() { return layer_child("hud_layer", "ingame_topbar") != nullptr; }

std::string date() {
  const Widget timeline = layer_child("top", "timeline_widget");
  const Widget text = timeline ? find(timeline, "date_text_sp") : nullptr;
  return text ? core::plain_game_text(raw_text(text)) : std::string();
}

int speed() {
  const auto f = binding::table().session.game_speed;
  return f ? f() : 0;
}

std::string speed_name(int speed) {
  if (speed < 1 || speed > 5) return {};
  return core::plain_game_text(localize("CURRENT_SPEED_TEXT_" + std::to_string(speed)));
}

std::string paused_word() { return core::plain_game_text(localize("PAUSED_BY_PLAYER")); }

std::string event_pause_reason() {
  // CURRENT_DATE_TOOLTIP: the date's lines, then GetPausedByEventReason, then "Click to toggle pause" only when no
  // event paused the game. So with an event's pause, the reason is the last line.
  const Widget timeline = layer_child("top", "timeline_widget");
  const Widget button = timeline ? find_any(timeline, "play_pause_button_tutorial_uses_this") : nullptr;
  if (!button) return {};
  const core::GameText t = core::clean_game_text(tooltip(button));
  return t.lines.size() >= 2 ? t.lines.back().text : std::string();
}

std::optional<bool> manually_paused() {
  const auto f = binding::table().session.manually_paused;
  if (!f) return std::nullopt;
  return f();
}

std::optional<bool> paused_by_event() {
  const auto f = binding::table().session.paused_by_event;
  if (!f) return std::nullopt;
  return f();
}

}  // namespace ck3::game::hud
