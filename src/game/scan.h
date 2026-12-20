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
  int order = 0;       // stacking order: layer index * 1000 + child index, higher on top; a layer's windows take
                       // their layer's windows' places in the order they were opened (scan.cpp, stack_by_opening)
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
// Every visible widget at or under `w`, depth first in the game's order, that `is` says yes to. The OUTERMOST ones:
// a match's own children are not looked in (the texts of a box, not a text's parts). No deeper than `max_depth`
// below `w`. A search that must not go into some part matches that part too and leaves it out of what it uses (the
// texts but not a grid's: all_where(w, is text or grid), then the texts).
template <class Is>
std::vector<Widget> all_where(Widget w, Is is, int max_depth = 40) {
  std::vector<Widget> out;
  const auto walk = [&](const auto& self, Widget x, int depth) -> void {
    if (!x || depth > max_depth || hidden(x)) return;
    if (is(x)) { out.push_back(x); return; }
    for (Widget k : children(x)) self(self, k, depth + 1);
  };
  walk(walk, w, 0);
  return out;
}
// The same, and inside each match too: every match at any depth.
template <class Is>
std::vector<Widget> every_where(Widget w, Is is, int max_depth = 40) {
  std::vector<Widget> out;
  const auto walk = [&](const auto& self, Widget x, int depth) -> void {
    if (!x || depth > max_depth || hidden(x)) return;
    if (is(x)) out.push_back(x);
    for (Widget k : children(x)) self(self, k, depth + 1);
  };
  walk(walk, w, 0);
  return out;
}
// The visible text widgets at or under `w` (all_where of is_text).
std::vector<Widget> texts_under(Widget w);
// The outermost visible widgets of that .gui name at or under `w`.
std::vector<Widget> named_under(Widget w, std::string_view name);
// A character's portrait (CGuiPortraitButton): a button whose tooltip is the character's.
bool is_portrait(Widget w);
// A coat of arms as a button: a button group around `coa_` buttons (another such group shows an opinion).
bool is_coat_of_arms(Widget w);
// What a message, a toast or a pop-up is about: a character's portrait or a title's coat of arms.
bool is_portrait_or_coat(Widget w);
// The visible portraits at or under `w`.
std::vector<Widget> portraits_under(Widget w);
// The speakable text of the first visible text widget of that name under `under`; empty when there is none.
std::string text_named(Widget under, std::string_view name);
// The same, a hidden text included (a text the game fills in while its box is folded away).
std::string text_named_any(Widget under, std::string_view name);
// For a list of entries (a grid, a feed): the first button of each of its shown children, in order.
std::vector<Widget> entry_buttons(Widget list);

// A widget kept from one render for a later frame (what a row's Enter clicks): the pointer and what it was then, its
// class and its .gui name. is_widget() says a kept pointer is on screen now; it cannot tell a new widget the game
// built where a destroyed one was (.claude/rules/binding.md). still() says it is on screen AND of the same class and
// name: such a widget of another kind is never clicked for the one kept.
struct Kept {
  Widget w = nullptr;
  const void* cls = nullptr;
  std::string name;
};
Kept keep(Widget w);
// The kept widget, when it is still that one as far as can be told; else null.
Widget still(const Kept& k);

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
// CALLS THE ENGINE: the same, with entry `index` in the middle of the view (the rows in view counted from those the
// grid has built), so the entries around it are built too: a list too long to build whole, read where it is.
void scroll_grid_centre(Widget grid, int index, int count);

// Whether a text already ends in punctuation of its own (in any of the game's languages).
bool ends_sentence(const std::string& text);
// Game text ready to speak: cleaned, and its lines joined the way the language joins sentences.
std::string speakable(const std::string& raw);

}  // namespace ck3::game
