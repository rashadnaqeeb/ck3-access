#include "app/dropdown_list.h"

#include <memory>

#include "core/overlay_screens.h"

namespace ck3::app::dropdown_list {
namespace {

struct Pending {
  core::Screen* screen;   // a registered screen: it lives as long as the core does
  std::string layer, surface, key, title;
  int waited = 0;
  bool listed = false;    // the option list has been shown
};
std::unique_ptr<Pending> g;
constexpr int kMaxWait = 30;   // ticks to wait for the game to make the rows: half a second

game::Widget dropdown_now(const Pending& p) {
  const game::Widget w = game::resolve(game::find_surface(p.layer, p.surface).widget, p.key);
  return w && game::is_dropdown(w) ? w : nullptr;
}

void close_game_list(const Pending& p) {
  const game::Widget w = dropdown_now(p);
  if (w && game::dropdown_expanded(w)) game::toggle_dropdown(w);
}

}  // namespace

void open(core::Screen& screen, const game::Surface& surface, std::string key, std::string title) {
  if (g) { close_game_list(*g); g.reset(); }
  auto p = std::make_unique<Pending>(Pending{&screen, surface.layer, surface.name, std::move(key), std::move(title)});
  const game::Widget w = dropdown_now(*p);
  if (!w || game::disabled(w)) return;
  if (!game::dropdown_expanded(w)) game::toggle_dropdown(w);
  g = std::move(p);
}

void tick() {
  if (!g) return;
  const game::Widget w = dropdown_now(*g);
  if (!w) { g.reset(); return; }   // the window went away
  if (!g->listed) {
    std::vector<std::string> options;
    for (game::Option& o : game::dropdown_options(w)) options.push_back(std::move(o.label));
    if (options.empty()) {
      if (++g->waited > kMaxWait) { close_game_list(*g); g.reset(); }
      return;
    }
    const std::string layer = g->layer, surface = g->surface, key = g->key;
    core::ChoiceScreen::open(*g->screen, g->title, std::move(options), game::dropdown_selected(w),
                             [layer, surface, key](int index) {
                               const game::Widget now = game::resolve(game::find_surface(layer, surface).widget, key);
                               if (now && game::is_dropdown(now)) game::dropdown_pick(now, index);
                             });
    g->listed = true;
    return;
  }
  // The option list is gone (a pick, or the player backed out): the game's list must not stay open behind it.
  if (g->screen->deepest()->key() != "overlay.choice") { close_game_list(*g); g.reset(); }
}

void reset() {
  if (g) close_game_list(*g);
  g.reset();
}

}  // namespace ck3::app::dropdown_list
