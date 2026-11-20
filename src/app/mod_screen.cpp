#include "app/mod_screen.h"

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
  return {{std::string(core::action_ids::Back), [this] { close(); }}};
}

core::NodeVtablePtr ModScreen::leaving(core::NodeVtablePtr vt) {
  if (!vt || !vt->on_activate) return vt;
  auto activate = vt->on_activate;
  vt->on_activate = [this, activate] { activate(); close(); };
  return vt;
}

namespace mod_screens {

void add(ModScreen* screen) { g_screens.push_back(screen); }

void toggle(std::string_view key) {
  if (!game::hud::in_game()) return;
  for (ModScreen* s : g_screens) {
    if (s->key() == key) s->is_open() ? s->close() : s->open();
    else s->close();
  }
}

void reset() { g_screens.clear(); }

}  // namespace mod_screens
}  // namespace ck3::app
