#pragma once
// What every screen modelled on one of the game's surfaces shares: it is up while its surface is, it is named by the
// window's own title, Escape goes to the game, and -- the reason this class exists -- IT GIVES ITS SURFACE BACK TO
// THE FALLBACK WHEN ITS MODEL NO LONGER FITS THE GAME.
//
// A model finds its parts by the names the game's .gui files give them. A game patch (or a mod of the game's
// interface) renames a part, and the model then builds half a screen, or nothing: the player hears silence where a
// window is. So a model SAYS when a part it cannot do without is missing, and the model is dropped AT ONCE until
// its surface closes: the generic fallback (surface_screen.h) reads the surface instead, flat and complete, and the
// log says what was missing.
//
// Missing means NOT IN THE WINDOW AT ALL, hidden or shown. The game builds a window's widgets from its .gui file
// when it makes the window; what comes later is only a part being shown (a menu fading in, a page switching). A
// part the window has but does not show yet is waited for, for as long as it takes (waiting()): nothing is
// wrong, and no time limit guesses how long the game will be (.claude/rules/screens.md, "Wait for a thing"). A
// model that builds nothing has nothing to say yet; only a missing part means it does not fit.
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/surface_screen.h"
#include "core/graph_builder.h"

namespace ck3::app {

class ModelledScreen : public core::Screen {
 public:
  // `fixed_layer` 0: a window, stacked among the game's other windows in the game's own order. Otherwise a screen
  // of the front end, which is not a window, at that layer.
  ModelledScreen(std::string key, std::string layer, std::string surface, int fixed_layer = 0);

  std::string_view key() const override { return key_; }
  bool is_active() override;
  int layer() const override { return order_; }
  bool wrap() const override { return true; }
  // The window's own title (`header_text`), in the game's language.
  std::string screen_name() const override;
  // Escape is the window's own shortcut for closing: the game answers it.
  std::vector<core::ScreenAction> actions() override;
  void build(core::GraphBuilder& b) final;

  // Dev (`core fail_screen KEY`): the screen with this key reports a missing part in every build, to see it give up.
  static void fail_on_request(std::string key);
  // Every time a model gave its surface back since the core started: "settings: not found: tabs" (`core screens`
  // lists them; the walk fails on one).
  static const std::vector<std::string>& give_ups();

 protected:
  // The screen's content, read from `surface` (checked: its widget is on screen).
  virtual void model(core::GraphBuilder& b, const game::Surface& surface) = 0;
  // More than the surface being up (a screen made of two surfaces).
  virtual bool ready(const game::Surface&) { return true; }
  // A second surface this screen reads, to be taken from the fallback and given back with the first.
  void also_claim(std::string layer, std::string surface);
  // A part the model cannot do without is not in the window at all. `what` is for the log: the name looked for.
  void missing(std::string_view what);
  // A part the model cannot do without is in the window but not shown yet: the model builds what it can (often
  // nothing) and is asked again next render.
  void waiting(std::string_view what);
  // One of the two: `in_window` says whether the window has the part at all (a game::find_any or
  // game::first_where_any of it).
  void lacking(std::string_view what, bool in_window) { in_window ? waiting(what) : missing(what); }
  // game::find, saying which of the two it is when the part is not showing.
  game::Widget need(game::Widget under, std::string_view name);
  // The screen's surface as last read; its widget is null when it is not showing.
  game::Surface surface_now() const { return showing(layer_name_, surface_name_); }

 private:
  std::string key_, layer_name_, surface_name_;
  std::vector<std::pair<std::string, std::string>> claims_;
  int fixed_layer_ = 0, order_ = 0;
  std::string missing_, waiting_;   // what the build in progress reported
  bool given_up_ = false;           // until the surface closes
};

}  // namespace ck3::app
