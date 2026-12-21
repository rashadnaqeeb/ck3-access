#pragma once
// The game's interface objects, behind names. Everything the mod knows about the insides of CPdxGui* lives in
// gui.cpp: which functions it calls (resolved by name when the core starts) and where members sit (the layout
// table, per platform and per game build). The rest of the mod sees widgets only through these functions.
//
// A Widget is a live pointer into the game. NEVER keep one across frames: the game frees widgets whenever it likes.
// Hold an identity (a name, a path) and find the widget again.
//
// Reading is the default. The functions that CALL INTO THE ENGINE are marked: click(), tooltip(), set_slider(),
// toggle_dropdown(), select_dropdown(), scroll_to(), link_tooltip(), focus() and unfocus().
// Game thread only.
#include <optional>
#include <utility>
#include <string>
#include <string_view>
#include <vector>

struct Services;

namespace ck3::game {

using Widget = void*;

// Resolves every name the GUI layer needs. False = the layer is off (`error` says which names are missing or which
// self-check failed) and every function below returns empty.
bool init(const Services* sv, std::string* error);
bool ready();
// The game's own count of interface frames (16 bits, it wraps), or -1 when it cannot be read. For measuring how
// often the mod is called against how often the game draws, and for waiting for the game to have run a frame.
int frame_counter();
// Whether the game has run a whole interface frame since frame_counter() said `then`: what the mod did before
// (a key handed over, a field focused) has been through the game's own frame. When the count cannot be read,
// true: the mod is called once a frame, and the next call comes after one.
bool frame_passed_since(int then);

// The GUI context's root widget, whose children are the layers; null before the game has a GUI.
Widget root();
// How deep a widget may hang below the root, for every walk UP the tree (is_widget, is_under, path): a guard against
// a broken parent chain, not a limit on the interface. The dynasty tree nests about four levels a generation, and a
// player's line runs thirty generations and more (seen 2026-12-21: 80 left its later generations unreadable).
inline constexpr int kMaxDepth = 512;
// Whether `w` is a widget that is ON SCREEN NOW: an object of a class the game knows that hangs from the root, each
// ancestor listing the one below among its children. This is the test for a pointer that was KEPT (a closure's
// widget, a focus's reference): a widget the game has destroyed fails it. It reads through the kernel all the way
// up (a few system calls per ancestor), so it is for the one widget about to be used, never for every widget of a walk.
// Everything below assumes it was checked: children() and parent() only ever return widgets taken from a live one.
bool is_widget(Widget w);

std::string class_name(Widget w);   // "CPdxGuiTextbox"
// The same, as a key: one pointer per class (compare keys, not texts); null for what is no widget. Cheap.
const void* class_key(Widget w);
std::string name(Widget w);         // the .gui file's name for it; often empty
bool hidden(Widget w);              // this widget's own flag; a visible widget under a hidden one is still unseen
bool disabled(Widget w);
// The .gui file's `alwaystransparent`: mouse clicks pass through the widget. Some screens bind it to "this is the
// chosen one" (the chosen bookmark cannot be clicked again), and it is then the only sign of the choice the
// widgets carry: the look comes from texture layers, which are not widgets.
bool mouse_through(Widget w);
std::vector<Widget> children(Widget w);
Widget parent(Widget w);
bool is_text(Widget w);             // CPdxGuiTextWidget or below
bool is_button(Widget w);           // CPdxGuiButtonBase or below (CPdxGuiButtonGroup is one)
bool is_window(Widget w);           // CPdxGuiWindow or below: one of the game's windows
// A text widget's formatted source (core/game_text.h cleans it). Empty for anything else.
std::string raw_text(Widget w);

// ---- the kinds of control (each is false for anything else; the readers below assume the kind was checked) ----
bool is_checkbox(Widget w);         // CPdxGuiCheckButton (a button too)
bool checked(Widget w);             // follows the game's data a frame after a click, not at once
bool is_slider(Widget w);           // CPdxGuiScrollBar: a value slider, or the scroll bar of a scroll area
struct SliderRange { float value = 0, min = 0, max = 0, step = 0; };
SliderRange slider(Widget w);
bool is_scroll_area(Widget w);      // CPdxGuiScrollArea: a list that scrolls
bool is_dropdown(Widget w);         // CPdxGuiDropdown
bool dropdown_expanded(Widget w);   // its list is open (the list's rows exist only while it is)
int dropdown_selected(Widget w);    // the index of the chosen option
bool is_editbox(Widget w);          // CPdxGuiEditbox: a text field
// A text field's caret: how many characters of its text are before it. (Its text is raw_text().)
int edit_caret(Widget editbox);
// The widget that has the game's keyboard focus (a text field being typed into), or null.
Widget focused();
// CALLS THE ENGINE: gives `w` the game's keyboard focus, the way the game does for a field it wants typed into
// (the save window's name field): a text field then takes what is typed, shows its caret and runs its
// editing-started callbacks. unfocus() takes the focus away from whoever has it; a text field then runs its
// editing-finished callbacks.
void focus(Widget w);
void unfocus();
// CALLS THE ENGINE: runs the game's keyboard shortcut for this key, as if the player had pressed it (a map mode's
// letter, zoom, pause): the game's own shortcut table, its checks (a hidden or disabled button, one under another
// window) and its sounds. `key_code` is SDL's key code (keys::key_code), `modifiers` the game's bits (1 Shift,
// 2 Ctrl, 4 Alt, 8 Cmd). Whether a shortcut took the key; false also where the binding has no way to ask.
// The mod's keys never reach the game while it owns the keyboard: this is how one is given to it on purpose.
bool run_shortcut(int key_code, unsigned modifiers);

// CPdxGuiGridBox (the .gui files' `fixedgridbox` and others): a grid filled from a list of the game's data.
// **It builds widgets only for the entries in view**: a list of 86 has 8 children. What is not in view cannot be
// read from widgets at all; a screen over such a list reads the game's data instead (game/rules.h is the first).
bool is_grid(Widget w);
int grid_columns(Widget w);         // how many entries it puts side by side; 0 = no limit set
// The entries a grid has built a widget for, as (slot, widget): the slot's column and row as the grid places it
// (its data model's entry is row * columns + column for a grid filled row by row). Only the entries in view.
struct GridItem { int column = 0, row = 0; Widget widget = nullptr; };
std::vector<GridItem> grid_items(Widget grid);
// How many columns and rows the grid's whole list fills, built or not ({0, 0} when it is empty; a list of one
// column: its length). Empty where the binding cannot say (Windows, for now).
std::optional<std::pair<int, int>> grid_extent(Widget grid);
// The stacking place a window of a layer shared with others takes (`layer/name`; scan.cpp works it out from the order
// the windows were opened, which is the mod's memory, not the game's): `computed`, kept for the replay.
int window_place(const std::string& window, int computed);
// CHANGES THE GAME'S WIDGET: makes a grid that builds only the entries in view (a fixedgridbox) build every entry,
// as a dynamicgridbox does, from its next update on (the game builds them a frame later; nothing else changes: the
// window looks the same, the entries out of view are clipped). For a list short enough to have whole (the decisions
// of a group, a window's tiles), never a list of thousands. Whether it changed the grid now (false when it builds
// every entry already, or the binding cannot say).
bool build_whole(Widget grid);
// A button drawn as pressed in or not (a tab, a toggle the .gui file gives `down = ...`): true while it is in.
// Empty for a button whose drawing class has no such state. An ordinary button's class has one whether or not the
// .gui file uses it (then it is always false), so a value here does not make a button a tab. Follows the game's data a frame after a click.
std::optional<bool> pressed_in(Widget w);
// The frame a plain push button or an icon draws (a `button_radio`'s `frame = "[BoolTo1And2(...)]"`: 1 not chosen, 2
// chosen; a skill's icon, `[SkillItem.GetFrame]`), or empty for any other drawing class, or where the binding does
// not know where it is kept.
std::optional<int> frame(Widget w);
// Where the widget's top left corner is on the screen, in pixels (x, y), as the game computes it to draw it: the
// order a picture shows things in (a perk tree's rows), where the widget tree's order is not the layout's.
// {-1, -1} when the binding cannot say.
std::pair<int, int> screen_position(Widget w);

// CALLS THE ENGINE: sets a slider as a drag would: the change-started callbacks, the value (clamped by the game
// to its range), the change-finished callbacks.
void set_slider(Widget slider, float value);
// CALLS THE ENGINE: opens a closed dropdown's list or closes an open one.
void toggle_dropdown(Widget dropdown);
// CALLS THE ENGINE: what the dropdown does when a row of its open list is pressed: row `index` becomes the chosen
// one, the list closes, the selection-changed callbacks run. (A row's button has no click of its own: the .gui
// file gives it `button_trigger = none`, and clicking it does nothing.) `row` is that row's widget.
void select_dropdown(Widget dropdown, Widget row, int index);
// CALLS THE ENGINE: scrolls `area` so `target`, a widget inside it, is in view.
void scroll_to(Widget area, Widget target);

// The game's own text for one of its localization keys ("GAME_RULE_BLOCKS_ACHIEVEMENTS"), in the game's language,
// as stored: formatted source, with nothing the text refers to filled in. Empty when the game has no such key.
// For the plain sentences the game keeps under a key and shows in a place the mod cannot read (a tooltip of a
// widget that does not exist yet); it saves the mod a string of its own in nine languages.
std::string localize(std::string_view key);

// DEV ONLY, CALLS THE ENGINE: has the game save a picture of what it is drawing to `path`, the way its own
// screenshot key does (the file appears a frame or two later). Works with the game in the background, takes no
// focus and needs no permission from macOS. False when this build of the game lacks the functions.
bool screenshot(const std::string& path);

// CALLS THE ENGINE: the game's own click handler for a button, with no modifier keys: its click callbacks and its
// click sound. It does not check the disabled flag; the caller must.
void click(Widget button);
// CALLS THE ENGINE: the game's own right-click handler for a button (dismiss an alert, a tip, a message; a portrait's
// interaction menu), its callbacks and its sound. Does nothing where the binding lacks it. The caller checks the
// disabled flag.
void right_click(Widget button);
// CALLS THE ENGINE: what a click on a text's linked words does, as the game's own click on them: `tag` is what the
// text carries after `ONCLICK:` ("CHARACTER,32650": that character's window opens). In a game only. False when the
// game took no such tag or the binding lacks it.
bool click_tag(Widget text, std::string_view tag);
// CALLS THE ENGINE: the same with no text around the words: what a click on a link to the object does ("TITLE,616":
// the Earldom of Thomond's title view opens, with the link's sound). Every handler the tag reaches reads only the tag.
bool open_tag(std::string_view tag);
// CALLS THE ENGINE: runs the widget's state of that name as the game would (a hover state's on_finish, which shows a
// part the game shows only under the mouse). False when the widget has no such state or the binding lacks it.
bool trigger_state(Widget w, std::string_view name);

// CALLS THE ENGINE: asks the widget for its tooltip the way the engine does when the mouse rests on it, with no
// mouse. May make the game build and cache a tooltip widget. Returns the tooltip's formatted source text; for a
// tooltip that is a widget of its own, the texts inside it, one per line, its title marked as a heading. Such a
// widget is filled in the way the engine fills it when it shows it (made visible, its data updated) and hidden
// again in the same call.
std::string tooltip(Widget w);

// CALLS THE ENGINE: the tooltip of a linked word. `tag` is what a formatted text carries after `TOOLTIP:`
// ("GAME_CONCEPT,culture", "GOVERNMENT_TYPE,feudal_government"); the game's own handler for such tags answers, as
// when the mouse rests on the word. The handler needs a text widget to act for: the first one at or under `near`,
// or any on screen when `near` is gone. Empty when nothing answers.
std::string link_tooltip(Widget near, const std::string& tag);

// A tooltip as the tooltip reader wants it: its formatted source, and the answers to the links of the text's own
// format in it (`tooltip:KEY`, game_text.h's kFormatTooltip), by KEY. Those can be asked only of the text that
// shows them, while it does: for a tooltip that is a widget of its own, while the mod has it filled in, so they are
// asked then and kept with it. (A tooltip that is only text has no widget to ask: none of its links is answered.)
struct TooltipText {
  std::string text;
  std::vector<std::pair<std::string, std::string>> format_links;
};
// CALLS THE ENGINE: tooltip(), link_tooltip() and format_link_tooltip(), with the answers to their format links.
TooltipText tooltip_with_links(Widget w);
TooltipText link_tooltip_with_links(Widget near, const std::string& tag);
TooltipText format_link_tooltip_with_links(Widget text, const std::string& tag);

// CALLS THE ENGINE: the tooltip of a link in a text's own format (`#tooltip:KEY words#!`: the names behind a merged
// message's "2 others"), which the game answers only for the mouse resting ON the words: the text is searched for
// the point where that link is (CPdxGuiGfxTypeTextWidget::GetTagForPosition, the game's own lookup), and the
// tooltip asked there. `tag` as the game's lookup gives it (text_tags). Empty when it is not found.
std::string format_link_tooltip(Widget text, const std::string& tag);
// DEV: every tag of the tooltip kind in a text, each with a point of it ("message_consolidation_names at 120,4").
std::vector<std::string> text_tags(Widget text);

}  // namespace ck3::game
