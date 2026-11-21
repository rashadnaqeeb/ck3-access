#include "app/mod_screen.h"

#include "game/audio.h"
#include "game/hud.h"

namespace ck3::app {
namespace {
std::vector<ModScreen*> g_screens;
}  // namespace

ModScreen::ModScreen(std::string key) : key_(std::move(key)) {}

bool ModScreen::is_active() {
  if (open_ && !game::hud::in_game()) open_ = false;
  return open_;
}

std::vector<core::ScreenAction> ModScreen::actions() {
  return {{std::string(core::action_ids::Back), [this] {
             close();
             if (plays_sounds()) game::audio::play(game::audio::kWindowHide);
           }}};
}

core::NodeVtablePtr ModScreen::leaving(core::NodeVtablePtr vt) {
  if (!vt || !vt->on_activate) return vt;
  auto activate = vt->on_activate;
  vt->on_activate = [this, activate] { activate(); close(); };
  return vt;
}

namespace mod_screens {

void add(ModScreen* screen) { g_screens.push_back(screen); }

// The player opening or closing one plays the game's own window sounds (the user, 2026-11-20); one opened in place
// of another plays only the opening. A screen left for a game's window (`leaving`) is silent: that window plays its
// own.
void toggle(std::string_view key) {
  if (!game::hud::in_game()) return;
  const char* sound = nullptr;
  for (ModScreen* s : g_screens) {
    if (s->key() == key) {
      if (s->plays_sounds()) sound = s->is_open() ? game::audio::kWindowHide : game::audio::kWindowShow;
      s->is_open() ? s->close() : s->open();
    } else {
      s->close();
    }
  }
  if (sound) game::audio::play(sound);
}

std::vector<std::string> open_keys() {
  std::vector<std::string> out;
  for (ModScreen* s : g_screens)
    if (s->is_open()) out.emplace_back(s->key());
  return out;
}

void reset() { g_screens.clear(); }

}  // namespace mod_screens
}  // namespace ck3::app
