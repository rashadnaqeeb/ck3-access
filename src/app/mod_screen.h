#pragma once
// A screen of the mod's own in a game (Alerts, Messages, Resources, In progress): opened by its key from anywhere
// in a game, over any of the game's windows and over events, and closed by Escape or its key again, back to where
// the player was. It is not one of the game's windows: nothing on screen changes when it opens, and the game's
// windows beneath keep their places. docs/design-notes.md, "The in-game hub".
#include <string>
#include <string_view>
#include <vector>

#include "core/graph_types.h"
#include "core/screen.h"
#include "app/modelled_screen.h"

namespace ck3::app {

class ModScreen : public core::Screen {
 public:
  // Above every window of the game's (theirs are 1000 + the game's own order, under 20000).
  static constexpr int kLayer = 100000;

  explicit ModScreen(std::string key);
  std::string_view key() const override { return key_; }
  // Open, and a game is being played (leaving the game closes it).
  bool is_active() override;
  int layer() const override { return kLayer; }
  bool wrap() const override { return true; }
  std::vector<core::ScreenAction> actions() override;
  void on_pop() override { open_ = false; }

  bool is_open() const { return open_; }
  // Whether opening and closing it plays the game's window sounds; not for one whose key the game sounds itself.
  virtual bool plays_sounds() const { return true; }
  // A row whose Enter opens one of the game's windows (an alert's, a resource's): this screen closes after it, so
  // the player is in the window that opened, not still in this screen over it.
  core::NodeVtablePtr leaving(core::NodeVtablePtr vt);
  void open() { open_ = true; }
  void close() { open_ = false; }
  // The screen's reading, through build_checked (modelled_screen.h): a part of the game's it reads that is gone is
  // said in a first row, and logged.
  void build(core::GraphBuilder& b) final {
    build_checked(b, parts_, key_, [this, &b] { model(b); });
  }

 protected:
  virtual void model(core::GraphBuilder& b) = 0;
  // How the model finds the game's parts (Parts, modelled_screen.h).
  Parts& parts() { return parts_; }

 private:
  Parts parts_;
  std::string key_;
  bool open_ = false;
};

namespace mod_screens {
// A mod screen the keys can open (it stays owned by the screen manager).
void add(ModScreen* screen);
// Opens the screen with this key, closing any other mod screen; closes it when it is the one open.
void toggle(std::string_view key);
// The keys of the ones open (a snapshot's record of the mod's state, app/snapshot.h).
std::vector<std::string> open_keys();
// Forget them (the core is stopping).
void reset();
}  // namespace mod_screens

}  // namespace ck3::app
