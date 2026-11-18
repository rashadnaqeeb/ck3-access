#include "app/surface_screen.h"

#include <set>

#include "core/graph_builder.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

std::vector<game::Surface> g_surfaces;
std::set<std::string> g_known, g_claimed;
bool g_base_registered = false;
int g_frame = 0;
bool g_stale = false;   // a surface was released: the fallback needs its screen before the next resolve

std::string surface_key(const std::string& layer, const std::string& name) { return "surface:" + layer + "/" + name; }
bool claimed(const game::Surface& s) { return g_claimed.count(surface_key(s.layer, s.name)) != 0; }

// Escape is the game's to answer on something the mod does not model: hand it over.
std::vector<core::ScreenAction> escape_to_game() {
  return {{std::string(core::action_ids::Back), [] { game::keys::pass_to_game(game::keys::Escape); }}};
}

void add_rows(core::GraphBuilder& b, ItemNodes& nodes, const game::Surface& surface, const std::string& prefix) {
  for (const game::Item& item : game::items(surface.widget))
    b.add_item(ItemNodes::id(item, prefix), nodes.node(surface, item, nodes.label(item, g_frame)));
}

}  // namespace

WindowScreen::WindowScreen(std::string layer, std::string name)
    : layer_name_(std::move(layer)), name_(std::move(name)), key_(surface_key(layer_name_, name_)) {}

bool WindowScreen::is_active() {
  const game::Surface s = showing(layer_name_, name_);
  if (!s.widget || claimed(s)) return false;   // claimed: a modelled screen that had given it up has it again
  order_ = 1000 + s.order;   // above every modelled base screen
  return true;
}

std::vector<core::ScreenAction> WindowScreen::actions() { return escape_to_game(); }

void WindowScreen::build(core::GraphBuilder& b) {
  const game::Surface s = showing(layer_name_, name_);
  if (!game::is_widget(s.widget)) return;
  b.begin_stop("rows");
  add_rows(b, nodes_, s, key_);
}

bool BaseScreen::is_active() {
  for (const game::Surface& s : g_surfaces)
    if (!s.window && !claimed(s)) return true;
  return false;
}

std::vector<core::ScreenAction> BaseScreen::actions() { return escape_to_game(); }

void BaseScreen::build(core::GraphBuilder& b) {
  for (const game::Surface& s : g_surfaces) {
    if (s.window || claimed(s) || !game::is_widget(s.widget)) continue;
    const std::string key = surface_key(s.layer, s.name);
    b.begin_stop(core::Key(key));
    add_rows(b, nodes_, s, key);
  }
}

void update_surfaces(core::ScreenManager& screens, int frame) {
  g_frame = frame;
  g_stale = false;
  g_surfaces = game::surfaces();
  if (!g_base_registered) {
    screens.register_screen(std::make_unique<BaseScreen>());
    g_base_registered = true;
  }
  for (const game::Surface& s : g_surfaces) {
    if (!s.window || claimed(s) || !g_known.insert(surface_key(s.layer, s.name)).second) continue;
    screens.register_screen(std::make_unique<WindowScreen>(s.layer, s.name));
  }
}

void claim(const std::string& layer, const std::string& name) { g_claimed.insert(surface_key(layer, name)); }
void release(const std::string& layer, const std::string& name) {
  g_claimed.erase(surface_key(layer, name));
  g_stale = true;
}
bool surfaces_stale() { return g_stale; }

game::Surface showing(const std::string& layer, const std::string& name) {
  for (const game::Surface& s : g_surfaces)
    if (s.layer == layer && s.name == name) return s;
  return {};
}

int current_frame() { return g_frame; }

void reset_surfaces() {
  g_surfaces.clear();
  g_known.clear();
  g_claimed.clear();
  g_base_registered = false;
  g_stale = false;
}

}  // namespace ck3::app
