#pragma once
// A generic reading of whatever the game is showing: which windows are up, and the controls and texts inside one.
// This is what the honest fallback screen is built from, for every window nobody has modelled yet. It knows no
// window by name. Game thread only; nothing here is kept across frames.
#include <string>
#include <vector>
#include "game/gui.h"

namespace ck3::game {

// A top-level thing on screen: a visible child of one of the root's layers. Later layers draw on top.
struct Surface {
  Widget widget = nullptr;
  std::string layer;   // the layer's name ("_layer_", "windows_layer", "confirmation", ...)
  std::string name;    // the surface's own name, or its class and position when it has none
  int order = 0;       // stacking order: layer index * 1000 + child index; higher is on top
  bool window = false; // one of the game's windows (CPdxGuiWindow), as against a panel that is always there
};

// One row of a surface.
struct Item {
  Widget widget = nullptr;   // the button (the OUTERMOST button when buttons nest: the click often belongs to the
                             // enclosing button group, CLAUDE.md "Game facts"), or the text widget
  bool button = false;
  bool disabled = false;
  std::string label;         // cleaned and joined; empty for a button with no text under it
  std::string key;           // a path of names and positions from the surface down: stable while the window's
                             // structure is
};

// The surfaces that hold something to read, bottom to top. In the base layer that is any visible child with a text
// or a button; above it, only one with a button (toasts and tooltips are not places to navigate).
std::vector<Surface> surfaces();
// The surface with this layer and name, if it is showing.
Surface find_surface(const std::string& layer, const std::string& name);
// The rows of a surface, in the game's own order.
std::vector<Item> items(Widget surface);

// Game text ready to speak: cleaned, and its lines joined the way the language joins sentences.
std::string speakable(const std::string& raw);

}  // namespace ck3::game
