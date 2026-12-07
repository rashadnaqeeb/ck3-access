#include "app/surface_screen.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <set>

#include "app/app.h"
#include "core/graph_builder.h"
#include "game/hud.h"
#include "game/keys.h"
#include "game/views.h"

namespace ck3::app {
namespace {

std::vector<game::Surface> g_surfaces;
std::set<std::string> g_known, g_claimed;
// The views the modelled screens know their windows by: each class, whether its claim stands (not given up), and its
// window as read this tick.
// A view's windows as read this tick, and those of them given back to the fallback by a screen that gave up (compared,
// never read: a screen takes its own back when its window closes).
struct ViewClaim { std::set<game::Widget> given_back; std::optional<std::vector<game::Widget>> windows; };
std::map<std::string, ViewClaim> g_views;
bool g_base_registered = false;
int g_frame = 0;
bool g_stale = false;   // a surface was released: the fallback needs its screen before the next resolve

// The game building its front end (see front_end_building in the header).
bool g_started = false;     // the first update has run
bool g_awaiting_gui = false;   // the core came up before the game had an interface, which has not shown yet
bool g_building = false;
std::vector<std::string> g_build_seen;   // the surfaces of the last read while building, by key (for the log)
std::chrono::steady_clock::time_point g_build_first;   // the first read of this building (for the log)
int g_build_changes = 0;
// The front end's views: children of the base layer. The game shows one at a time, two while one fades into the
// other, and all of them at once only while it builds the front end, at start-up and on leaving a game (LIVE
// 2026-11-19). Counted by the game's own view objects (game/views.h), whatever a mod names their windows; where the
// game cannot say (this platform's binding), by the windows' names, and a view a mod renamed is then not counted: at
// worst the building is read.
constexpr const char* kFrontEndViewClasses[] = {"CFrontEndMainView", "CJominiFrontEndMultiplayerView", "CFrontEndLoadView",
                                                "CFrontEndGameSetupView", "CJominiFrontEndCreditsView"};
constexpr const char* kFrontEndViews[] = {"mainmenu_panel_bottom", "JominiMultiplayerView", "mainmenu_load",
                                          "frontend_bookmarks", "JominiFrontEndCreditsView"};
constexpr int kBuildingViews = 3;
int front_end_views(const std::vector<game::Surface>& surfaces) {
  int n = 0;
  bool known = false;
  for (const char* cls : kFrontEndViewClasses) {
    const std::optional<game::Widget> w = game::views::window(cls);
    if (!w) continue;
    known = true;
    for (const game::Surface& s : surfaces)
      if (*w && s.widget == *w) n++;
  }
  if (known) return n;
  for (const game::Surface& s : surfaces)
    if (s.layer == "_layer_")
      for (const char* view : kFrontEndViews)
        if (s.name == view) n++;
  return n;
}

// A game starting (see hud_settled in the header).
struct GameStart {
  bool begun = false;    // a game is there
  bool filled = false;   // its HUD shows its date
  bool done = false;     // and has run a frame since
  int since = 0;         // the game's frame it came in, then the one the date was first seen in
};
GameStart g_game;

// The game's loading screen (loading.cpp): a new game's interface is put up behind it.
bool is_load_screen(const game::Surface& s) { return s.layer == "_layer_" && s.name == "load_screen"; }

bool game_is_starting(const std::vector<game::Surface>& now, bool first_update) {
  if (!game::hud::in_game()) { g_game = {}; return false; }
  if (first_update) g_game.done = true;   // a core loaded into a running game reads at once
  if (g_game.done) return false;
  if (!g_game.begun) { g_game.begun = true; g_game.since = game::frame_counter(); }
  if (!g_game.filled) {
    if (!game::frame_passed_since(g_game.since)) return true;   // windows no frame has hidden yet
    if (now.empty() || std::any_of(now.begin(), now.end(), is_load_screen)) return true;
    if (!game::hud::shown()) return false;   // a new game's lobby, a full-screen view: read; the HUD is still to come
    if (game::hud::ready()) { g_game.filled = true; g_game.since = game::frame_counter(); }
    return true;
  }
  g_game.done = game::frame_passed_since(g_game.since);   // the date is there a frame before the rest
  return !g_game.done;
}

std::string surface_key(const std::string& layer, const std::string& name) { return "surface:" + layer + "/" + name; }

// Panels the game builds as plain widgets that behave as windows (the user, 2026-11-20): they open over the game
// on a key or a click and close again, so focus goes to them as to any window. Each with the key that closes it
// when Escape does not (the outliner is a toggle, `q`).
struct PanelWindow { const char* layer; const char* name; int close_key; };
constexpr PanelWindow kPanelWindows[] = {
    {"windows_layer", "outliner_window", game::keys::Q},
    {"hud_layer", "hud_ruler_objective", game::keys::Escape},
    // "pick a place on the map": the map is needed to pick, but the panel and its Cancel are read
    {"_layer_", "place_rally_point_window", game::keys::Escape},
    {"_layer_", "potential_task_location_window", game::keys::Escape},
    {"_layer_", "select_men_at_arms_origin_window", game::keys::Escape},
    {"_layer_", "select_title_troop_assignment_window", game::keys::Escape},
    {"_layer_", "window_select_raise_troops_at_location", game::keys::Escape},
    {"_layer_", "potential_plan_location_window", game::keys::Escape},
};
const PanelWindow* panel_window(const std::string& layer, const std::string& name) {
  for (const PanelWindow& p : kPanelWindows)
    if (layer == p.layer && name == p.name) return &p;
  return nullptr;
}
bool claimed(const game::Surface& s) {
  if (g_claimed.count(surface_key(s.layer, s.name))) return true;
  for (const auto& [cls, v] : g_views)
    if (v.windows && std::find(v.windows->begin(), v.windows->end(), s.widget) != v.windows->end() &&
        !v.given_back.count(s.widget))
      return true;
  return false;
}

// Escape is the game's to answer on something the mod does not model: hand it over.
std::vector<core::ScreenAction> escape_to_game() {
  return {{std::string(core::action_ids::Back), [] { game::keys::pass_to_game(game::keys::Escape); }}};
}

// The rows of a surface, in the game's order; a list of characters in it is read as a table (character_table.h) where
// its first row would be.
void add_rows(core::GraphBuilder& b, ItemNodes& nodes, CharacterTable* table, const game::Surface& surface,
              const std::string& prefix) {
  const std::vector<CharacterTable::Found> lists = table ? CharacterTable::find(surface.widget) : std::vector<CharacterTable::Found>{};
  // One table per screen: a window with two lists reads the second as plain rows.
  const CharacterTable::Found* list = lists.empty() ? nullptr : &lists.front();
  bool emitted = false;
  const std::vector<game::Item> items = game::items(surface.widget);
  for (std::size_t i = 0; i < items.size(); ++i) {
    const game::Item& item = items[i];
    if (list && CharacterTable::under(*list, item.widget)) {
      if (!emitted) table->emit(b, surface, *list, prefix + ":characters");
      emitted = true;
      continue;
    }
    // a text naming the unnamed control beside it is that control's (captions, item_nodes.h), not a row
    if (captions::is_caption(items, i)) continue;
    b.add_item(ItemNodes::id(item, prefix), nodes.node(surface, item, nodes.label(items, i, g_frame)));
  }
  if (list && !emitted) table->emit(b, surface, *list, prefix + ":characters");
}

}  // namespace

void read_rows(core::GraphBuilder& b, ItemNodes& nodes, CharacterTable* table, const game::Surface& surface,
               const std::string& prefix) {
  add_rows(b, nodes, table, surface, prefix);
}

WindowScreen::WindowScreen(std::string layer, std::string name)
    : layer_name_(std::move(layer)), name_(std::move(name)), key_(surface_key(layer_name_, name_)) {}

bool WindowScreen::is_active() {
  const game::Surface s = showing(layer_name_, name_);
  if (!s.widget || claimed(s)) return false;   // claimed: a modelled screen that had given it up has it again
  order_ = 1000 + s.order;   // above every modelled base screen
  return true;
}

std::vector<core::ScreenAction> WindowScreen::actions() {
  if (const PanelWindow* p = panel_window(layer_name_, name_); p && p->close_key != game::keys::Escape) {
    const int key = p->close_key;
    return {{std::string(core::action_ids::Back), [key] { game::keys::give_shortcut(key, 0); }}};
  }
  return escape_to_game();
}

void WindowScreen::build(core::GraphBuilder& b) {
  const game::Surface s = showing(layer_name_, name_);
  if (!game::is_widget(s.widget)) return;
  b.begin_stop("rows");
  add_rows(b, nodes_, &table_, s, key_);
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
    add_rows(b, nodes_, nullptr, s, key);
  }
}

void update_surfaces(core::ScreenManager& screens, int frame) {
  g_frame = frame;
  g_stale = false;
  if (!g_base_registered) {
    screens.register_screen(std::make_unique<BaseScreen>());
    g_base_registered = true;
  }
  // While the game builds its front end it shows every view of it at once, and several windows (the multiplayer
  // ones, Save Game, the account), for some frames to some seconds, before it hides all but one; read then, they
  // made the mod speak a search field and a row of tabs before "Main menu", at start-up and on leaving a game. So
  // nothing is read while three or more views show: the thing itself, however long the game takes. A core that
  // starts before the game has any interface (the game being launched) counts that time as building too; a core
  // loaded into a running game reads at once.
  const bool first_update = !g_started;
  if (!g_started) { g_started = true; g_awaiting_gui = !game::root(); }
  std::vector<game::Surface> now = game::surfaces();
  if (g_awaiting_gui && !now.empty()) g_awaiting_gui = false;
  // (A moment with nothing showing at all, in the middle of it, is still the building: seen between the stray views
  // and the main menu at start-up.)
  const bool building = g_awaiting_gui || front_end_views(now) >= kBuildingViews || (g_building && now.empty());
  const auto t = std::chrono::steady_clock::now();
  if (building) {
    std::vector<std::string> seen;
    for (const game::Surface& s : now) seen.push_back(surface_key(s.layer, s.name));
    if (!seen.empty() && seen != g_build_seen) {
      if (g_build_changes == 0) g_build_first = t;
      g_build_changes++;
      g_build_seen = std::move(seen);
    }
    g_building = true;
    g_surfaces.clear();
    return;
  }
  if (g_building) {
    log_line("the front end was built: it showed one view " +
             std::to_string(static_cast<int>(std::chrono::duration<double>(t - g_build_first).count() * 1000)) +
             " ms after its first read, through " + std::to_string(g_build_changes) + " different sets of surfaces; " +
             std::to_string(now.size()) + " showing now");
    g_building = false;
    g_build_seen.clear();
    g_build_changes = 0;
  }
  if (game_is_starting(now, first_update)) {
    std::erase_if(now, [](const game::Surface& s) { return !is_load_screen(s); });
    g_surfaces = std::move(now);
    return;
  }
  for (game::Surface& s : now)
    if (panel_window(s.layer, s.name)) s.window = true;
  for (auto& [cls, v] : g_views) v.windows = game::views::windows(cls);
  g_surfaces = std::move(now);
  for (const game::Surface& s : g_surfaces) {
    if (!s.window || claimed(s) || !g_known.insert(surface_key(s.layer, s.name)).second) continue;
    screens.register_screen(std::make_unique<WindowScreen>(s.layer, s.name));
  }
}

void claim(const std::string& layer, const std::string& name) { g_claimed.insert(surface_key(layer, name)); }
void claim_view(const std::string& cls) { g_views[cls]; }
void give_back(const std::string& cls, game::Widget window) {
  if (!window) return;
  g_views[cls].given_back.insert(window);
  g_stale = true;
}
void take_back(const std::string& cls, game::Widget window) { g_views[cls].given_back.erase(window); }
std::optional<std::vector<game::Widget>> view_now(const std::string& cls) {
  const auto it = g_views.find(cls);
  return it == g_views.end() ? std::nullopt : it->second.windows;
}
void release(const std::string& layer, const std::string& name) {
  g_claimed.erase(surface_key(layer, name));
  g_stale = true;
}
bool surfaces_stale() {
  return g_stale || std::any_of(g_surfaces.begin(), g_surfaces.end(),
                                [](const game::Surface& s) { return !game::is_widget(s.widget); });
}

game::Surface showing(const std::string& layer, const std::string& name) {
  for (const game::Surface& s : g_surfaces)
    if (s.layer == layer && s.name == name) return s;
  return {};
}

int current_frame() { return g_frame; }

const std::vector<game::Surface>& surfaces_now() { return g_surfaces; }

bool front_end_building() { return g_building; }
bool hud_settled() { return g_game.done; }

void reset_surfaces() {
  g_surfaces.clear();
  g_known.clear();
  g_claimed.clear();
  g_views.clear();
  g_base_registered = false;
  g_stale = false;
  g_started = g_awaiting_gui = g_building = false;
  g_game = {};
  g_build_seen.clear();
  g_build_changes = 0;
}

}  // namespace ck3::app
