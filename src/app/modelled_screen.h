#pragma once
// What every screen modelled on one of the game's surfaces shares: it is up while its surface is, it is named by the
// window's own title, Escape goes to the game, and -- the reason this class exists -- IT GIVES ITS SURFACE BACK TO
// THE FALLBACK WHEN ITS MODEL NO LONGER FITS THE GAME.
//
// A model finds its parts by the names the game's .gui files give them. A game patch (or a mod of the game's
// interface) renames a part, and the model then builds half a screen, or nothing: the player hears silence where a
// window is. So a model SAYS when a part it cannot do without is missing (missing(), need()), and a model that
// reports one, or builds nothing at all, for kGiveUpAfter frames running is dropped until its surface closes: the
// generic fallback (surface_screen.h) reads the surface instead, flat and complete, and the log says what was
// missing. The frames of grace are for a window that is still fading in.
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

  static constexpr int kGiveUpAfter = 240;   // frames: four seconds
  // Dev (`core fail_screen KEY`): the screen with this key reports a missing part in every build, to see it give up.
  static void fail_on_request(std::string key);

 protected:
  // The screen's content, read from `surface` (checked: its widget is on screen).
  virtual void model(core::GraphBuilder& b, const game::Surface& surface) = 0;
  // More than the surface being up (a screen made of two surfaces).
  virtual bool ready(const game::Surface&) { return true; }
  // A second surface this screen reads, to be taken from the fallback and given back with the first.
  void also_claim(std::string layer, std::string surface);
  // A part the model cannot do without is not there. `what` is for the log: the name looked for.
  void missing(std::string_view what);
  // game::find, saying so when there is none.
  game::Widget need(game::Widget under, std::string_view name);
  // The screen's surface as last read; its widget is null when it is not showing.
  game::Surface surface_now() const { return showing(layer_name_, surface_name_); }

 private:
  std::string key_, layer_name_, surface_name_;
  std::vector<std::pair<std::string, std::string>> claims_;
  int fixed_layer_ = 0, order_ = 0;
  std::string missing_;       // what the build in progress reported
  int failing_since_ = -1;    // the frame of the first of the failed builds in a row; -1 = the last one was whole
  bool given_up_ = false;     // until the surface closes
};

}  // namespace ck3::app
