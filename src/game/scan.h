#pragma once
// A generic reading of whatever the game is showing: which windows are up, and the controls and texts inside one.
// This is what the honest fallback screen is built from, for every window nobody has modelled yet. It knows no
// window by name. Game thread only; nothing here is kept across frames.
#include <optional>
#include <string>
#include <string_view>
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
enum class Kind { Text, Button, Toggle, Slider, Dropdown, Edit };
struct Item {
  Widget widget = nullptr;   // the control (the OUTERMOST button when buttons nest: the click often belongs to the
                             // enclosing button group, docs/game-facts.md), or the text widget
  Kind kind = Kind::Text;
  bool button = false;       // any control, as against a text
  bool disabled = false;
  std::string label;         // cleaned and joined; empty for a control with no text under it
  std::string value;         // Slider: the number. Dropdown: the option showing. Edit: what the field holds.
  bool checked = false;      // Toggle
  std::optional<bool> selected;   // Button: pressed in or not, for a button that has such a state (a tab)
  std::string key;           // a path of names and positions from the surface down: stable while the window's
                             // structure is
};

// The surfaces that hold something to read, bottom to top. In the base layer that is any visible child with a text
// or a button; above it, only one with a button (toasts and tooltips are not places to navigate).
std::vector<Surface> surfaces();
// The surface with this layer and name, if it is showing.
Surface find_surface(const std::string& layer, const std::string& name);
// The rows under a widget (a surface, or any part of one), in the game's own order. A scroll area's own scroll bar
// and its arrow buttons are never rows: the mod scrolls for the player.
std::vector<Item> items(Widget surface);
// The one row a control widget makes (what items() would say for it), with `key` as its path.
Item describe(Widget control, std::string key);
// The key items() would give `w`, a widget under `surface`; empty when it is not under it.
std::string path(Widget surface, Widget w);
// The widget a row's key leads to under `surface` now, or null when the structure changed.
Widget resolve(Widget surface, const std::string& key);
// The first visible widget of that name under `w` (not `w` itself), depth first; null when there is none.
Widget find(Widget w, std::string_view name);
// The same, hidden widgets included: whether the window HAS such a part at all, shown or not.
Widget find_any(Widget w, std::string_view name);
// A widget's children that are not hidden themselves.
std::vector<Widget> shown_children(Widget w);
// Whether `w` is `ancestor` or anywhere under it.
bool is_under(Widget w, Widget ancestor);
// The first visible widget at or under `w`, depth first, that `is` says yes to; null when there is none.
template <class Is>
Widget first_where(Widget w, Is is, int depth = 0) {
  if (depth > 40 || hidden(w)) return nullptr;
  if (is(w)) return w;
  for (Widget k : children(w))
    if (Widget found = first_where(k, is, depth + 1)) return found;
  return nullptr;
}
// The same, hidden widgets included.
template <class Is>
Widget first_where_any(Widget w, Is is, int depth = 0) {
  if (depth > 40) return nullptr;
  if (is(w)) return w;
  for (Widget k : children(w))
    if (Widget found = first_where_any(k, is, depth + 1)) return found;
  return nullptr;
}
// The visible texts under a widget, cleaned, joined the way the language joins a list.
std::string label_of(Widget w);

// Whether a Toggle row is on: the check box may be the control itself or sit inside the button that takes the click.
bool toggle_checked(Widget control);

// A dropdown's value as shown while it is closed.
std::string dropdown_value(Widget dropdown);
// An OPEN dropdown's options. The game makes the list's rows only while the list is open, and a frame or so after
// it opens: empty until then (app/dropdown_list.h runs the sequence).
struct Option { std::string label; bool disabled = false; };
std::vector<Option> dropdown_options(Widget dropdown);
// CALLS THE ENGINE: picks option `index` of an open dropdown the way a press on that row does; the game then
// closes the list. False when there is no such row or it is disabled.
bool dropdown_pick(Widget dropdown, int index);

// CALLS THE ENGINE: scrolls every scroll area above `w` so `w` is in view.
void scroll_into_view(Widget w);

// CALLS THE ENGINE: scrolls the list around `grid` so that entry `index` of its `count` is in view, whether or not
// the grid has built a widget for it (gui.h, is_grid): by the scroll bar, as far down as the entry's row is down
// the list.
void scroll_grid_to(Widget grid, int index, int count);

// Whether a text already ends in punctuation of its own (in any of the game's languages).
bool ends_sentence(const std::string& text);
// Game text ready to speak: cleaned, and its lines joined the way the language joins sentences.
std::string speakable(const std::string& raw);

}  // namespace ck3::game
