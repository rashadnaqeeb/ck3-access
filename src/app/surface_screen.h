#pragma once
// The honest fallback, for everything nobody has modelled. It reads what the game laid out: every button and every
// text, in order. Two kinds of screen come out of the scan (game/scan.h):
//  - a WindowScreen for each of the game's windows (CPdxGuiWindow) that is showing, stacked in the game's own
//    drawing order, so the topmost window has the keyboard and what is beneath keeps its place;
//  - one BaseScreen for everything else on screen (the menu panels, the in-game bars), each panel a Tab-stop.
// A modelled screen takes a surface away from the fallback with claim().
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "app/character_table.h"
#include "app/item_nodes.h"
#include "core/screen.h"
#include "game/scan.h"

namespace ck3::app {

class WindowScreen : public core::Screen {
 public:
  WindowScreen(std::string layer, std::string name);
  std::string_view key() const override { return key_; }
  bool is_active() override;
  int layer() const override { return order_; }
  void build(core::GraphBuilder& b) override;
  std::vector<core::ScreenAction> actions() override;
  void on_update() override { table_.update(); }

 private:
  std::string layer_name_, name_, key_;
  int order_ = 0;
  ItemNodes nodes_{*this};
  CharacterTable table_{*this};
};

class BaseScreen : public core::Screen {
 public:
  std::string_view key() const override { return "surface:base"; }
  bool is_active() override;
  int layer() const override { return 0; }
  bool wrap() const override { return true; }
  void build(core::GraphBuilder& b) override;
  std::vector<core::ScreenAction> actions() override;

 private:
  ItemNodes nodes_{*this};
};

// The fallback's reading of a surface, for a modelled screen that keeps a window's own rows as they are and adds to
// them (the army window and the map): every row in the game's order, a list of characters as a table.
void read_rows(core::GraphBuilder& b, ItemNodes& nodes, CharacterTable* table, const game::Surface& surface,
               const std::string& prefix);
// Once per tick, before the screen manager's: reads the surfaces showing now and makes a screen for any new window.
void update_surfaces(core::ScreenManager& screens, int frame);
// A surface a modelled screen owns: the fallback stays away from it.
void claim(const std::string& layer, const std::string& name);
// The modelled screen gives the surface up (app/modelled_screen.h): the fallback reads it from the next tick.
void release(const std::string& layer, const std::string& name);
// A surface was released since the last update_surfaces: run it again before the screens are resolved, or the
// screen beneath would have the keyboard for a tick or two and announce itself. So too when a surface last read has
// been destroyed: the game may have put another in its place (a new game's loading screen, replaced half way by a
// second one with the same tip: taken for closed and open again, it was read twice; LIVE 2026-12-07).
bool surfaces_stale();
// A surface a modelled screen knows by its VIEW (game/views.h: the game's own object behind the window, which no mod
// can rename): the fallback stays away from that view's windows whatever their name. A screen that gives up gives
// back its own window of the view (others share it: one dialog's model failing leaves the other dialogs' alone), and
// takes it back when it closes.
void claim_view(const std::string& cls);
void give_back(const std::string& cls, game::Widget window);
void take_back(const std::string& cls, game::Widget window);
// The windows of a claimed view (game/views.h, windows) as read this tick: empty when it has none now, nullopt when
// the game cannot say (this platform's binding, an older snapshot): then the screen goes by its surface's name.
std::optional<std::vector<game::Widget>> view_now(const std::string& cls);
// The surface with this layer and name as last read; its widget is null when it is not showing.
game::Surface showing(const std::string& layer, const std::string& name);
int current_frame();
// Every surface as last read, bottom to top.
const std::vector<game::Surface>& surfaces_now();
// The game is building its front end (at start-up, from before it has an interface; on leaving a game): no surface
// is read meanwhile (update_surfaces), and the loading screen of loading.cpp says so.
bool front_end_building();
// The HUD of the game being played is all there. A loaded game puts its interface up over four frames (LIVE
// 2026-12-07): first windows that no frame has hidden yet (Save Game, the login, an AI debugging one), then nothing,
// then the HUD without its texts, then the date but not all the rest (tooltips without their titles, buttons about to
// hide). A new game shows its lobby first, which is read, and its HUD after it. Meanwhile no surface but the loading
// screen is read, and the hub and the announcer wait, until a whole frame of the game's has run since the date came.
bool hud_settled();
// Forget everything (the core is stopping).
void reset_surfaces();

}  // namespace ck3::app
