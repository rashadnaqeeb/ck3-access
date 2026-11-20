#include "game/audio.h"

#include "game/binding.h"

namespace ck3::game::audio {

void play(const char* event) {
  const binding::Table& t = binding::table();
  if (!t.audio_missing.empty() || !t.audio.instance || !t.audio.play_event || !event) return;
  if (!t.audio.instance()) return;   // PlaySfxEvent reads the context without checking it
  const binding::GameString path(event);
  t.audio.play_event(&path);
}

}  // namespace ck3::game::audio
