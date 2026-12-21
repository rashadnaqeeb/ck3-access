// gui.h: the game's interface objects, read and operated through the game binding (game/binding.h). No address, no
// offset and no symbol spelling lives in this file: `at.` is the layout table and `fn.` the game's functions, both
// filled in per platform and per game build.
#include "game/gui.h"
#include "game/record.h"

#include "core/game_text.h"

#include <algorithm>
#include <cstring>
#include <functional>

#include "game/binding.h"
#include "game/internal.h"
#include "host.h"

namespace ck3::game {
namespace {

using binding::Class;

// Room for a CPdxGuiTooltip on the stack; the layout table says how much the game needs.
constexpr size_t kTooltipRoom = 0x200;

const Services* g_sv = nullptr;
bool g_ready = false;
bool g_layout_checked = false;   // the one check of the layout against the live game has passed
const binding::Layout& at = binding::table().at;
const binding::Gui& fn = binding::table().gui;

// An object of a class the game's symbol table knows, read through the kernel: it cannot fault. This is all that can
// be asked of a widget that hangs from nothing (a tooltip's own widget, the root itself).
bool known_object(const void* w) { return g_ready && w && g_sv->vtable_name(w) != nullptr; }

template <class T>
T field(Widget w, size_t offset) {
  T value;
  std::memcpy(&value, static_cast<const char*>(w) + offset, sizeof(T));
  return value;
}

// The texts of a tooltip widget, one per line. The text the .gui files name `title` is the tooltip's heading: its
// look comes from the widget, not from markup, so it is given the markup of a heading here (core/game_text.h).
// A character's personality ("Balanced", under the cooltip's `AI_personality`: gui/shared/cooltip.gui) is marked with
// a style of the mod's own, `ck3access_personality`, which nothing shows: it tells it from the relation line above it
// (TextLine::tags), which a character with no relation to the player does not have.
void collect_texts(Widget w, int depth, std::string& out, bool personality = false) {
  if (depth > 40 || hidden(w)) return;
  personality = personality || name(w) == "AI_personality";
  if (is_text(w)) {
    std::string t = raw_text(w);
    if (!t.empty()) {
      if (name(w) == "title" && t.find('\x15') == std::string::npos) t = "\x15T " + t + "\x15!";
      if (personality) t = "\x15" "ck3access_personality " + t + "\x15!";
      if (!out.empty()) out += '\n';
      out += t;
    }
  }
  for (Widget k : children(w)) collect_texts(k, depth + 1, out, personality);
}

Widget first_text(Widget w, int depth) {
  if (depth > 60) return nullptr;
  if (is_text(w)) return w;
  for (Widget k : children(w))
    if (Widget t = first_text(k, depth + 1)) return t;
  return nullptr;
}

// Set while a tooltip is read for the tooltip reader: the answers to the format links in it go here (TooltipText).
std::vector<std::pair<std::string, std::string>>* g_format_answers = nullptr;
std::string format_link_answer(Widget text, const std::string& tag);   // below: format_link_tooltip, unguarded

// Every `tooltip:KEY` link in the shown texts under `w`, answered by its own text now (the tooltip is filled in).
void answer_format_links(Widget w, int depth, std::vector<std::pair<std::string, std::string>>& out) {
  if (depth > 40 || hidden(w)) return;
  if (is_text(w)) {
    const std::string raw = raw_text(w);
    if (raw.find("\x15tooltip:") != std::string::npos)
      for (const core::TextLink& link : core::clean_game_text(raw).links) {
        if (link.kind != core::kFormatTooltip) continue;
        bool known = false;
        for (const auto& [key, answer] : out) known = known || key == link.key;
        if (!known) out.emplace_back(link.key, format_link_answer(w, link.key));
      }
  }
  for (Widget k : children(w)) answer_format_links(k, depth + 1, out);
}

// What a filled-in CPdxGuiTooltip says, then its destructor: the tooltip holds counted references to its text
// objects, and one never destroyed keeps them alive for good   [CPdxGuiTooltip::~CPdxGuiTooltip].
std::string read_tooltip(void* context, unsigned char* tip) {
  void* text_object = nullptr;
  void* tip_widget = nullptr;
  std::memcpy(&text_object, tip + at.tooltip_text, sizeof text_object);
  std::memcpy(&tip_widget, tip + at.tooltip_widget, sizeof tip_widget);
  std::string out;
  if (text_object) {
    for (size_t offset : at.tooltip_text_strings) {
      std::string s = binding::guarded_string(static_cast<char*>(text_object) + offset);
      if (s.empty() || out.find(s) != std::string::npos) continue;
      if (!out.empty()) out += '\n';
      out += s;
    }
  }
  if (known_object(tip_widget)) {   // it hangs from nothing: is_widget() would say no
    // A tooltip that is a widget stays hidden and EMPTY until the game shows it. Do what the game does then
    // [CPdxGuiContext::UpdateActiveTooltip]: make it visible, have the data manager fill in what is bound to the
    // game's data, read it, and put it back as it was.
    const bool was_hidden = hidden(tip_widget);
    void* manager = nullptr;
    uint16_t tick = 0;
    const bool can_fill = fn.set_visible && fn.update_data && binding::known(at.context_data_manager) && binding::known(at.context_data_tick);
    if (can_fill) {
      g_sv->read(static_cast<char*>(context) + at.context_data_manager, &manager, sizeof manager);
      g_sv->read(static_cast<char*>(context) + at.context_data_tick, &tick, sizeof tick);
    }
    if (was_hidden && can_fill) fn.set_visible(tip_widget, true, false);
    if (manager) fn.update_data(manager, tip_widget, tick);
    std::string inner;
    collect_texts(tip_widget, 0, inner);
    if (g_format_answers) {   // asked one level deep: an answer's own format links are not asked in turn
      std::vector<std::pair<std::string, std::string>>* answers = g_format_answers;
      g_format_answers = nullptr;
      answer_format_links(tip_widget, 0, *answers);
      g_format_answers = answers;
    }
    if (was_hidden && can_fill) fn.set_visible(tip_widget, false, false);
    if (!inner.empty()) out += (out.empty() ? "" : "\n") + inner;
  }
  fn.tooltip_destroy(tip);
  return out;
}

}  // namespace

namespace internal {
const Services* services() { return g_sv; }
}  // namespace internal

bool init(const Services* sv, std::string* error) {
  g_sv = sv;
  g_ready = false;
  const binding::Table& t = binding::table();
  if (!t.gui_missing.empty()) {
    if (error) *error = "names not found in the game: " + t.gui_missing;
    return false;
  }
  g_layout_checked = false;
  if (!fn.get_context || !binding::known(at.context_root) || !binding::known(at.widget_children) ||
      !binding::known(at.widget_child_count) || !binding::known(at.widget_parent) || !binding::known(at.widget_flags) ||
      !binding::known(at.widget_name) || !binding::known(at.slot_get_text)) {
    if (error) *error = "the binding lacks what it takes to read a widget (the context, or a widget's children, parent, flags, name or text)";
    return false;
  }
  // THE GAME HANGS ON EXIT once a linked word's tooltip has been made (seen 2026-11-18; docs/devlog.md). The game
  // keeps every such tooltip widget in a global, `(anonymous namespace)::TooltipHelper`
  // (source/interface/tag_tooltip_callbacks.cpp): an array of { asker, counted holder }, its data pointer first
  // [STooltipHelper::GetTooltipWidget, read whole]. The game's shutdown destroys the widgets with the rest of the
  // interface; then, when the process exits, the global's destructor [~STooltipHelper, read whole] destroys each
  // of them a second time, faults, and the game's crash handler never returns: the window is gone and the process
  // stays. The destructor does nothing when the data pointer is null, so the pointer is cleared at that moment,
  // between the shutdown and the destructors. What it pointed to is left to the dying process.
  if (fn.tooltip_helper && sv->zero_at_exit) sv->zero_at_exit(fn.tooltip_helper, sizeof(void*), fn.game_atexit);
  g_ready = true;
  return true;
}

bool ready() { return g_ready; }

int frame_counter() {
  if (!g_ready || !binding::known(at.context_data_tick)) return -1;
  void* context = fn.get_context();
  uint16_t tick = 0;
  if (!context || !g_sv->read(static_cast<char*>(context) + at.context_data_tick, &tick, sizeof tick)) return -1;
  return tick;
}

bool frame_passed_since(int then) {
  const int now = frame_counter();
  if (now < 0 || then < 0) return true;
  return ((now - then) & 0xffff) >= 2;   // the frame `then` was read in may have been half done: one more whole one
}

Widget root() {
  if (!g_ready) return nullptr;
  void* context = fn.get_context();
  void* r = nullptr;
  if (!context || !g_sv->read(static_cast<char*>(context) + at.context_root, &r, sizeof r)) return nullptr;
  if (!known_object(r)) return nullptr;
  if (!g_layout_checked) {
    // THE LAYOUT, CHECKED AGAINST THE LIVE GAME, once, before anything is read through it: the root must be a
    // widget with children, and each of them must name the root as its parent. A table that belongs to another
    // build fails here, and the layer goes off rather than read (and speak) through wrong offsets.
    const std::vector<Widget> layers = children(r);
    if (layers.empty()) return nullptr;      // the interface is not built yet: ask again later
    // The root hangs from nothing. (On Windows the member before the root is the default layer, which passes the
    // test below as well as the root does: it was taken for the root for an hour on 2026-11-18.)
    if (field<Widget>(r, at.widget_parent) != nullptr) {
      g_sv->log("gui: THE LAYOUT DOES NOT FIT THIS GAME: the root has a parent. The GUI layer is off.");
      g_ready = false;
      return nullptr;
    }
    for (Widget layer : layers) {
      if (field<Widget>(layer, at.widget_parent) == r) continue;
      g_sv->log("gui: THE LAYOUT DOES NOT FIT THIS GAME: a child of the root does not name the root as its parent. The GUI layer is off.");
      g_ready = false;
      return nullptr;
    }
    g_layout_checked = true;
    g_sv->log("gui: layout check passed: the root has %zu layers, each naming it as its parent", layers.size());
  }
  return r;
}

// "Has a vtable" was the whole test until 2026-11-18, and it is not enough for a pointer a screen kept: a widget the
// game destroyed keeps its vtable pointer until its memory is used again, so a dead widget passed, and the click or
// the virtual call that followed went into a destroyed object. What the game does to a widget it destroys
// [CPdxGuiWidget::DestroyWidgetInternal, read whole]: destroys its children, tells the context, calls
// SetParent(null) -- which takes it out of its parent's list of children and clears its parent pointer
// [CPdxGuiWidget::SetParent, read as far as the store of the new parent] -- drops its drawing object, and sets
// bit 0x1 of its flags. So a widget on screen is one that is not flagged destroyed and HANGS FROM THE ROOT: every
// ancestor lists the one below among its children. Every read on the way is through the kernel, because every
// pointer on the way came out of memory that may be stale.
// What this cannot tell: a NEW widget that the game built at the very address of the dead one, under the same
// parent. The kind is checked by every caller (is_button and so on), and a key acts on a render made in the same
// tick, so that leaves a line of text read from the wrong row for at most a few frames.
bool is_widget(Widget w) {
  if (!known_object(w)) return false;
  const Widget top = root();
  if (!top) return false;
  std::vector<void*> siblings;
  uint16_t flags = 0;
  if (!g_sv->read(static_cast<const char*>(w) + at.widget_flags, &flags, sizeof flags) || (flags & at.flag_destroyed)) return false;
  const void* here = w;
  for (int depth = 0; depth < kMaxDepth; depth++) {
    if (here == top) return true;
    const void* up = nullptr;
    void** array = nullptr;
    int count = 0;
    if (!g_sv->read(static_cast<const char*>(here) + at.widget_parent, &up, sizeof up) || !known_object(up)) return false;
    if (!g_sv->read(static_cast<const char*>(up) + at.widget_children, &array, sizeof array)) return false;
    if (!g_sv->read(static_cast<const char*>(up) + at.widget_child_count, &count, sizeof count)) return false;
    if (!array || count <= 0 || count > 200000) return false;
    siblings.resize(static_cast<size_t>(count));
    if (!g_sv->read(array, siblings.data(), siblings.size() * sizeof(void*))) return false;
    if (std::find(siblings.begin(), siblings.end(), here) == siblings.end()) return false;
    here = up;
  }
  return false;
}

namespace {

// TWO KINDS OF POINTER. One a screen kept from an earlier frame (a closure's widget): the game may have freed it,
// so is_widget() above asks the loader, which reads through the kernel and cannot fault. And one taken THIS tick
// out of a live widget's own members (its children, its parent, its drawing object, its strings): that memory is
// the game's own, which the game itself walks every frame, and reading it through the kernel cost a system call
// per widget: 9% of the game's main thread with the 218 achievements on screen (`sample`, 2026-11-18). These are
// read directly. What stays checked is the class: the object's vtable pointer must be one the loader knows, asked
// once per class and remembered (g_known_vptrs).
// Those two readers are the platform's: binding::class_key and binding::live_string.

}  // namespace

std::string class_name(Widget w) { return g_ready && w ? binding::class_name(w) : std::string(); }
const void* class_key(Widget w) { return g_ready && w ? binding::class_key(w) : nullptr; }

std::string name(Widget w) { return binding::live_string(static_cast<const char*>(w) + at.widget_name); }
bool hidden(Widget w) { return (field<uint16_t>(w, at.widget_flags) & at.flag_hidden) != 0; }
bool disabled(Widget w) { return (field<uint16_t>(w, at.widget_flags) & at.flag_disabled) != 0; }
bool mouse_through(Widget w) { return (field<uint16_t>(w, at.widget_flags) & at.flag_mouse_through) != 0; }

std::vector<Widget> children(Widget w) {
  std::vector<Widget> out;
  void** array = field<void**>(w, at.widget_children);
  const int count = field<int>(w, at.widget_child_count);
  // The cap is only against a garbage count: the Encyclopedia's All Pages list has more than 5,000 children, and
  // a cap of 5,000 here once made that list silently empty.
  if (!array || count <= 0 || count > 200000) return out;
  out.reserve(static_cast<size_t>(count));
  for (int i = 0; i < count; i++)
    if (binding::class_key(array[i])) out.push_back(array[i]);
  return out;
}

Widget parent(Widget w) {
  Widget p = field<Widget>(w, at.widget_parent);
  return binding::class_key(p) ? p : nullptr;
}

bool is_text(Widget w) { return binding::is_a(w, Class::Text); }
bool is_button(Widget w) { return binding::is_a(w, Class::Button); }
bool is_window(Widget w) { return binding::is_a(w, Class::Window); }

std::string raw_text(Widget w) {
  if (!is_text(w)) return {};
  void** vtable = field<void**>(w, 0);
  void* get_text = vtable[at.slot_get_text];
  if (!get_text) return {};
  return binding::live_string(reinterpret_cast<const void* (*)(const void*)>(get_text)(w));
}

bool is_checkbox(Widget w) { return binding::known(at.check_checked) && binding::is_a(w, Class::CheckButton); }
bool checked(Widget w) { return field<uint8_t>(w, at.check_checked) != 0; }
bool is_slider(Widget w) { return binding::known(at.scroll_value) && binding::is_a(w, Class::ScrollBar); }
SliderRange slider(Widget w) {
  return {field<float>(w, at.scroll_value), field<float>(w, at.scroll_min), field<float>(w, at.scroll_max),
          field<float>(w, at.scroll_step)};
}
bool is_scroll_area(Widget w) { return binding::is_a(w, Class::ScrollArea); }
bool is_dropdown(Widget w) { return binding::known(at.dropdown_selected) && binding::is_a(w, Class::Dropdown); }
bool dropdown_expanded(Widget w) { return field<uint8_t>(w, at.dropdown_expanded) != 0; }
int dropdown_selected(Widget w) { return field<int>(w, at.dropdown_selected); }
bool is_editbox(Widget w) { return binding::is_a(w, Class::Editbox); }
bool is_grid(Widget w) { return binding::is_a(w, Class::GridBox); }
int edit_caret(Widget w) { return binding::known(at.edit_caret) && is_editbox(w) ? static_cast<int>(field<uint32_t>(w, at.edit_caret)) : 0; }
Widget focused() {
  if (!g_ready) return nullptr;
  if (!binding::known(at.context_focus)) return nullptr;
  void* context = fn.get_context();
  void* w = nullptr;
  if (!context || !g_sv->read(static_cast<char*>(context) + at.context_focus, &w, sizeof w)) return nullptr;
  return w;
}
void focus(Widget w) {
  if (g_ready && fn.set_focus && is_widget(w)) fn.set_focus(w, at.focus_reason);
}
void unfocus() {
  if (!g_ready || !fn.set_focus_widget) return;
  if (void* context = fn.get_context()) fn.set_focus_widget(context, nullptr, 0, at.focus_reason);
}
bool run_shortcut(int key_code, unsigned modifiers) {
  if (!g_ready || !fn.shortcut_manager || !fn.check_shortcuts) return false;
  void* context = fn.get_context();
  void* manager = context ? fn.shortcut_manager(context) : nullptr;
  if (!manager) return false;
  return fn.check_shortcuts(manager, focused(), key_code, modifiers);
}
int grid_columns(Widget w) { return binding::known(at.grid_columns) && is_grid(w) ? field<int>(w, at.grid_columns) : 0; }

bool build_whole(Widget grid) {
  if (!g_ready || !binding::known(at.grid_in_view_only) || !is_grid(grid)) return false;
  uint8_t* in_view_only = static_cast<uint8_t*>(grid) + at.grid_in_view_only;
  if (*in_view_only == 0) return false;
  *in_view_only = 0;
  return true;
}

std::vector<GridItem> grid_items(Widget grid) {
  std::vector<GridItem> out;
  if (!binding::known(at.grid_items) || !binding::known(at.grid_item_count) || !binding::known(at.grid_flip) ||
      !is_grid(grid))
    return out;
  const unsigned char* items = field<const unsigned char*>(grid, at.grid_items);
  const int n = field<int>(grid, at.grid_item_count);
  if (!items || n <= 0 || n > 100000) return out;
  const bool flip = field<uint8_t>(grid, at.grid_flip) != 0;
  for (int i = 0; i < n; ++i) {
    int slot[2];
    Widget w = nullptr;
    std::memcpy(slot, items + i * 16, sizeof slot);
    std::memcpy(&w, items + i * 16 + 8, sizeof w);
    if (!w) continue;
    out.push_back(flip ? GridItem{slot[1], slot[0], w} : GridItem{slot[0], slot[1], w});
  }
  return out;
}

namespace {
std::pair<int, int> grid_extent_read(Widget grid) {
  if (!binding::known(at.grid_max_slot) || !binding::known(at.grid_flip) || !is_grid(grid)) return {-1, -1};
  int slot[2];
  std::memcpy(slot, static_cast<const unsigned char*>(grid) + at.grid_max_slot, sizeof slot);
  const bool flip = field<uint8_t>(grid, at.grid_flip) != 0;
  const int column = flip ? slot[1] : slot[0], row = flip ? slot[0] : slot[1];
  if (column < 0 || row < 0) return {0, 0};
  if (column > 1000000 || row > 1000000) return {-1, -1};
  return {column + 1, row + 1};
}
}  // namespace

std::optional<std::pair<int, int>> grid_extent(Widget grid) {
  const std::pair<int, int> e = record::kept("gui.grid_extent", grid, "", grid_extent_read(grid));
  if (e.first < 0) return std::nullopt;
  return e;
}

std::optional<bool> pressed_in(Widget w) {
  // Two classes draw a button with a `down = ...` state, and each keeps the flag at its own place.
  if (!binding::known(at.widget_gfx)) return std::nullopt;
  void* gfx = field<void*>(w, at.widget_gfx);
  if (!gfx) return std::nullopt;
  const std::optional<size_t> offset = binding::down_flag(gfx);
  if (!offset || !binding::known(*offset)) return std::nullopt;
  uint8_t down = 0;
  std::memcpy(&down, static_cast<char*>(gfx) + *offset, 1);
  return down != 0;
}

static std::pair<int, int> screen_position_read(Widget w) {
  if (!g_ready || !fn.map_to_screen || !w) return {-1, -1};
  const binding::Vec2 origin{0, 0};
  const binding::Vec2 at_screen = fn.map_to_screen(w, &origin);
  return {static_cast<int>(at_screen.x), static_cast<int>(at_screen.y)};
}

int window_place(const std::string& window, int computed) { return record::kept("scan.window_place", nullptr, window, computed); }

std::pair<int, int> screen_position(Widget w) { return record::kept("gui.screen_position", w, "", screen_position_read(w)); }

std::optional<int> frame(Widget w) {
  if (!binding::known(at.widget_gfx) || !binding::known(at.sprite_frame)) return std::nullopt;
  void* gfx = field<void*>(w, at.widget_gfx);
  const std::optional<size_t> sprite = gfx ? binding::gfx_sprite(gfx) : std::nullopt;
  if (!sprite) return std::nullopt;
  int32_t f = 0;
  std::memcpy(&f, static_cast<char*>(gfx) + *sprite + at.sprite_frame, sizeof f);
  return f;
}

void set_slider(Widget slider_widget, float value) {
  if (!g_ready || !fn.scroll_change_start || !fn.scroll_set_value || !fn.scroll_change_finish || !is_slider(slider_widget)) return;
  fn.scroll_change_start(slider_widget);
  fn.scroll_set_value(slider_widget, value);
  fn.scroll_change_finish(slider_widget);
}

void toggle_dropdown(Widget dropdown) {
  if (g_ready && fn.dropdown_toggle && is_dropdown(dropdown)) fn.dropdown_toggle(dropdown);
}

void select_dropdown(Widget dropdown, Widget row, int index) {
  if (!g_ready || !fn.dropdown_item_selected || !is_dropdown(dropdown) || index < 0) return;
  const int cell[2] = {0, index};   // CVector<int, 2>: column, row; GetSelectedIndex reads the second   [ItemSelected]
  fn.dropdown_item_selected(dropdown, row, cell);
}

void scroll_to(Widget area, Widget target) {
  if (!g_ready || !fn.scroll_to_widget || !is_scroll_area(area) || !is_widget(target)) return;
  const float no_margin[4] = {0, 0, 0, 0};   // SPdxGuiMargin: four floats   [CPdxGuiScrollArea::ScrollToRect]
  fn.scroll_to_widget(area, target, no_margin);
}

static std::string localize_read(std::string_view key) {
  if (!g_ready || !fn.localize || key.empty()) return {};
  const binding::StringView in{key.data(), static_cast<int32_t>(key.size()), 0, {0, 0, 0}};
  const binding::StringView out = fn.localize(&in);
  if (!out.data || out.size <= 0 || out.size > (1 << 20) || out.data == key.data()) return {};
  std::string text(static_cast<std::size_t>(out.size), '\0');
  if (!g_sv->read(out.data, text.data(), text.size())) return {};
  return text == key ? std::string() : text;
}

std::string localize(std::string_view key) {
  return record::kept("gui.localize", nullptr, key, localize_read(key));
}

bool screenshot(const std::string& path) {
  if (!g_ready || !fn.queue_render_task || !fn.take_screenshot || !fn.task_ptr_destroy || path.empty()) return false;
  // What the game's own screenshot key does: a task for its render thread that saves the frame it has just drawn.
  // The task is this library's code: it runs within a frame or two, long before a reload could unload it.
  // QueueRenderTask is static, takes the function alone, and RETURNS a counted pointer through the caller's buffer:
  // called as a function returning nothing it wrote through a stale register and faulted (2026-11-18).
  const std::function<void()> task = [path, take = fn.take_screenshot] { take(&path); };
  const binding::TaskPtr handle = fn.queue_render_task(&task);   // released at once: nothing here waits for the task
  return true;
}

void click(Widget button) {
  if (!g_ready || !fn.on_click || !is_button(button)) return;
  const uint32_t no_modifiers = 0;
  fn.on_click(button, &no_modifiers);
}

bool trigger_state(Widget w, std::string_view name) {
  if (!g_ready || !fn.trigger_state || !w || name.empty()) return false;
  const binding::StringView view{name.data(), static_cast<int32_t>(name.size()), 0, {0, 0, 0}};
  return fn.trigger_state(w, &view);
}

bool click_tag(Widget text, std::string_view tag) {
  if (!g_ready || !fn.click_tag || !text || !is_text(text) || tag.empty()) return false;
  const binding::StringView view{tag.data(), static_cast<int32_t>(tag.size()), 0, {0, 0, 0}};
  return fn.click_tag(text, nullptr, view);   // no handler reads the event
}

bool open_tag(std::string_view tag) {
  if (!g_ready || !fn.click_tag || tag.empty()) return false;
  const binding::StringView view{tag.data(), static_cast<int32_t>(tag.size()), 0, {0, 0, 0}};
  // ClickableTagCallback passes the text and the event on untouched; the handler for a TITLE (HandlePdxRefTag
  // <CLandedTitle, 37>, read whole 2026-11-22) reads only the tag: the id after the comma, OpenViewData(37, title)
  // and the link's sound.
  return fn.click_tag(nullptr, nullptr, view);
}

void right_click(Widget button) {
  if (!g_ready || !fn.on_right_click || !is_button(button)) return;
  const uint32_t no_modifiers = 0;
  fn.on_right_click(button, &no_modifiers);
}

namespace {
bool can_read_tooltips() {
  return fn.tooltip_destroy && fn.tooltip_event_vptr && binding::known(at.tooltip_text) && binding::known(at.tooltip_widget) &&
         binding::known(at.tooltip_text_strings[0]) && at.tooltip_size <= kTooltipRoom;
}
}  // namespace

static std::string tooltip_read(Widget w) {
  if (!g_ready || !fn.event_helper || !can_read_tooltips() || !is_widget(w)) return {};
  void* context = fn.get_context();
  if (!context) return {};
  alignas(16) unsigned char tip[kTooltipRoom] = {};
  alignas(16) unsigned char event[binding::kTooltipEventRoom] = {};
  binding::make_tooltip_event(event, tip);
  fn.event_helper(context, w, w, event);
  return read_tooltip(context, tip);
}

std::string tooltip(Widget w) {
  return record::kept("gui.tooltip", w, "", tooltip_read(w));
}

static std::string link_tooltip_read(Widget near, const std::string& tag) {
  if (!g_ready || !fn.tag_tooltip || !can_read_tooltips() || tag.empty()) return {};
  void* context = fn.get_context();
  if (!context) return {};
  // The handler dereferences the text widget it is given (a null one faulted, 2026-11-18): always a real one.
  Widget source = is_widget(near) ? first_text(near, 0) : nullptr;
  if (!source) {
    const Widget r = root();
    source = r ? first_text(r, 0) : nullptr;
  }
  if (!source) return {};
  alignas(16) unsigned char tip[kTooltipRoom] = {};
  alignas(16) unsigned char event[binding::kTooltipEventRoom] = {};
  binding::make_tooltip_event(event, tip);
  fn.tag_tooltip(context, source, event, &tag);   // the game's string is this build's std::string (binding.h)
  return read_tooltip(context, tip);
}

std::string link_tooltip(Widget near, const std::string& tag) {
  return record::kept("gui.link_tooltip", near, tag, link_tooltip_read(near, tag));
}

namespace {

// The point of a text where a tag of the tooltip kind says `want` (or, with `want` empty, every distinct tag and
// one point of it). The text's own local space, as CPdxGuiTextWidget::TooltipEvent gives it to GetTagForPosition;
// scanned in steps of three units, which no word is narrower than.
struct TagPoint { std::string tag; binding::Vec2 at; };
std::vector<TagPoint> scan_tags(Widget text, const std::string& want) {
  std::vector<TagPoint> found;
  if (!g_ready || !fn.text_tag_at || !fn.tooltip_tag_kind || !binding::known(at.widget_gfx) ||
      !binding::known(at.widget_size) || !(is_widget(text) || known_object(text)) || !is_text(text))
    return found;   // (a tooltip's own text hangs from nothing: is_widget says no, but it is a live object)
  void* gfx = field<void*>(text, at.widget_gfx);
  if (!binding::is_text_gfx(gfx)) return found;
  const float width = field<float>(text, at.widget_size), height = field<float>(text, at.widget_size + 4);
  if (!(width > 0 && height > 0 && width < 10000 && height < 10000)) return found;
  // A text filled in this moment (a tooltip the mod has just had filled) is not laid out until it is drawn: lay it
  // out as drawing does, or the lookup finds nothing in it.
  if (fn.text_layout && binding::known(at.text_gfx_data)) {
    void** vtable = field<void**>(text, 0);
    auto get_text = reinterpret_cast<const void* (*)(const void*)>(vtable[at.slot_get_text]);
    const void* string = get_text ? get_text(text) : nullptr;
    if (string)
      fn.text_layout(gfx, static_cast<char*>(gfx) + at.text_gfx_data, string,
                     reinterpret_cast<const binding::Vec2*>(static_cast<char*>(text) + at.widget_size));
  }
  binding::GameString tag;
  for (float y = 1; y < height; y += 3)
    for (float x = 1; x < width; x += 3) {
      const binding::Vec2 local{x, y};
      tag.clear();
      if (!fn.text_tag_at(gfx, &local, fn.tooltip_tag_kind, &tag) || tag.empty()) continue;
      if (!want.empty()) {
        if (tag == want) return {{tag, local}};
        continue;
      }
      bool seen = false;
      for (const TagPoint& t : found) seen = seen || t.tag == tag;
      if (!seen) found.push_back({tag, local});
    }
  return found;
}

}  // namespace

std::string format_link_tooltip(Widget text, const std::string& tag) {
  return record::kept("gui.format_link_tooltip", text, tag, format_link_answer(text, tag));
}

namespace {
std::string format_link_answer(Widget text, const std::string& tag) {
  if (!g_ready || !fn.event_helper || !fn.local_to_screen || !can_read_tooltips() || tag.empty()) return {};
  const std::vector<TagPoint> points = scan_tags(text, tag);
  if (points.empty()) return {};
  void* context = fn.get_context();
  if (!context) return {};
  const binding::Vec2 screen = fn.local_to_screen(text, &points.front().at);
  alignas(16) unsigned char tip[kTooltipRoom] = {};
  alignas(16) unsigned char event[binding::kTooltipEventRoom] = {};
  binding::make_tooltip_event(event, tip, screen.x, screen.y);
  fn.event_helper(context, text, text, event);
  return read_tooltip(context, tip);
}

template <class Read>
TooltipText with_links(Read read) {
  TooltipText out;
  std::vector<std::pair<std::string, std::string>>* outer = g_format_answers;
  g_format_answers = &out.format_links;
  out.text = read();
  g_format_answers = outer;
  return out;
}
}  // namespace

TooltipText tooltip_with_links(Widget w) {
  return record::kept("gui.tooltip_with_links", w, "", with_links([&] { return tooltip(w); }));
}
TooltipText link_tooltip_with_links(Widget near, const std::string& tag) {
  return record::kept("gui.link_tooltip_with_links", near, tag, with_links([&] { return link_tooltip(near, tag); }));
}
TooltipText format_link_tooltip_with_links(Widget text, const std::string& tag) {
  return record::kept("gui.format_link_tooltip_with_links", text, tag,
                      with_links([&] { return format_link_answer(text, tag); }));
}

static std::vector<std::string> text_tags_read(Widget text) {
  std::vector<std::string> out;
  for (const TagPoint& t : scan_tags(text, {}))
    out.push_back(t.tag + " at " + std::to_string(static_cast<int>(t.at.x)) + "," + std::to_string(static_cast<int>(t.at.y)));
  return out;
}

std::vector<std::string> text_tags(Widget text) {
  return record::kept("gui.text_tags", text, "", text_tags_read(text));
}

}  // namespace ck3::game
