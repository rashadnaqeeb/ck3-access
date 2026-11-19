#include "app/surface_screen.h"

#include <chrono>
#include <set>

#include "app/app.h"
#include "core/graph_builder.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

std::vector<game::Surface> g_surfaces;
std::set<std::string> g_known, g_claimed;
bool g_base_registered = false;
int g_frame = 0;
bool g_stale = false;   // a surface was released: the fallback needs its screen before the next resolve

// The game starting up (see interface_starting in the header).
enum class Start { Unknown, Starting, Up };
Start g_start = Start::Unknown;
std::vector<std::string> g_start_seen;   // the surfaces of the last read while starting, by key
std::chrono::steady_clock::time_point g_start_since, g_start_first;   // the set's last change; the interface's first read
int g_start_changes = 0;
constexpr double kSettleSeconds = 0.5;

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
  if (!g_base_registered) {
    screens.register_screen(std::make_unique<BaseScreen>());
    g_base_registered = true;
  }
  // A core that starts before the game has an interface (the game being launched) waits for it to settle. The
  // game builds every view of the front end at once and shows them all for some frames (the multiplayer windows,
  // Load Game, New Game, the credits, all over the main menu) before it hides all but one; read then, they made
  // the mod speak a search field and a row of tabs before "Main menu". So nothing is read until the set of surfaces
  // has stayed the same for half a second. A core loaded into a running game reads at once.
  if (g_start == Start::Unknown) g_start = game::root() ? Start::Up : Start::Starting;
  if (g_start == Start::Starting) {
    std::vector<game::Surface> now = game::surfaces();
    std::vector<std::string> seen;
    for (const game::Surface& s : now) seen.push_back(surface_key(s.layer, s.name));
    const auto t = std::chrono::steady_clock::now();
    if (seen.empty() || seen != g_start_seen) {
      if (!seen.empty() && g_start_seen.empty()) g_start_first = t;
      if (!seen.empty()) g_start_changes++;
      g_start_seen = std::move(seen);
      g_start_since = t;
      g_surfaces.clear();
      return;
    }
    if (std::chrono::duration<double>(t - g_start_since).count() < kSettleSeconds) {
      g_surfaces.clear();
      return;
    }
    g_start = Start::Up;
    log_line("start-up: the interface settled " +
             std::to_string(static_cast<int>(std::chrono::duration<double>(t - g_start_first).count() * 1000)) +
             " ms after it first showed, through " + std::to_string(g_start_changes) + " different sets of surfaces; " +
             std::to_string(g_start_seen.size()) + " showing now");
    g_start_seen.clear();
    g_start_changes = 0;
    g_surfaces = std::move(now);
  } else {
    g_surfaces = game::surfaces();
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

bool interface_starting() { return g_start == Start::Starting; }

void reset_surfaces() {
  g_surfaces.clear();
  g_known.clear();
  g_claimed.clear();
  g_base_registered = false;
  g_stale = false;
  g_start = Start::Unknown;
  g_start_seen.clear();
}

}  // namespace ck3::app
