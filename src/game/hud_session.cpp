// The game session's own answers about time (game/hud.h): through the binding, recorded for a snapshot.
#include "game/binding.h"
#include "game/hud.h"
#include "game/record.h"

namespace ck3::game::hud {

int speed() {
  const auto f = binding::table().session.game_speed;
  return record::kept("hud.speed", nullptr, "", f ? f() : 0);
}

std::optional<bool> manually_paused() {
  const auto f = binding::table().session.manually_paused;
  return record::kept("hud.manually_paused", nullptr, "", f ? std::optional<bool>(f()) : std::nullopt);
}

std::optional<bool> paused_by_event() {
  const auto f = binding::table().session.paused_by_event;
  return record::kept("hud.paused_by_event", nullptr, "", f ? std::optional<bool>(f()) : std::nullopt);
}

}  // namespace ck3::game::hud
