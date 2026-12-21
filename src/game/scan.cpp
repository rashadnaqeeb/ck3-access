#include "game/scan.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <cstdio>

#include "core/game_text.h"
#include "core/loc.h"

namespace ck3::game {
namespace {

// One step of a row's path: the widget's name when it has one that no sibling shares (a list's rows are all called
// the same), else its class or name with its position.
std::string segment(const std::vector<Widget>& siblings, std::size_t index) {
  const std::string n = name(siblings[index]);
  if (n.empty()) return class_name(siblings[index]) + "#" + std::to_string(index);
  for (std::size_t i = 0; i < siblings.size(); i++)
    if (i != index && name(siblings[i]) == n) return n + "#" + std::to_string(index);
  return n;
}

bool has_content(Widget w, bool need_button, int depth) {
  if (depth > 60 || hidden(w)) return false;
  if (is_button(w)) return true;
  if (!need_button && is_text(w)) return true;
  for (Widget k : children(w))
    if (has_content(k, need_button, depth + 1)) return true;
  return false;
}

// Every text under a button, in order, as one label.
void button_texts(Widget w, int depth, std::vector<std::string>& out) {
  if (depth > 40 || hidden(w)) return;
  if (is_text(w)) {
    std::string t = speakable(raw_text(w));
    if (!t.empty()) out.push_back(std::move(t));
  }
  for (Widget k : children(w)) button_texts(k, depth + 1, out);
}

std::string joined(const std::vector<std::string>& texts) {
  const std::string& sep = loc::current().punctuation().list;
  std::string out;
  for (const std::string& t : texts) out += (out.empty() ? "" : sep) + t;
  return out;
}

// A number as a person would say it: no trailing zeros, no "-0".
std::string number_text(float v) {
  char buffer[32];
  std::snprintf(buffer, sizeof buffer, "%.2f", static_cast<double>(v));
  std::string s = buffer;
  while (s.back() == '0') s.pop_back();
  if (s.back() == '.') s.pop_back();
  return s == "-0" ? "0" : s;
}

// The buttons of an open dropdown's list, in order: the rows under its scroll area.
void list_buttons(Widget w, int depth, std::vector<Widget>& out) {
  if (depth > 20 || hidden(w) || is_slider(w)) return;
  if (is_button(w)) { out.push_back(w); return; }
  for (Widget k : children(w)) list_buttons(k, depth + 1, out);
}
// A dropdown's open rows, one per entry of its list: the entries are the children of the grid in its scrolling area,
// and an entry may hold more than one button (the character lists' filters draw an empty highlight button beside the
// one with the option's name, LIVE 2026-11-20), so an entry is the first of its buttons that says something.
std::vector<Widget> dropdown_rows(Widget dropdown) {
  std::vector<Widget> out;
  for (Widget k : children(dropdown)) {
    if (!is_scroll_area(k)) continue;
    Widget grid = nullptr;
    for (Widget c : children(k))
      if (!hidden(c) && is_grid(c)) { grid = c; break; }
    if (!grid) { list_buttons(k, 0, out); continue; }
    for (Widget entry : children(grid)) {
      if (hidden(entry)) continue;
      std::vector<Widget> buttons;
      list_buttons(entry, 0, buttons);
      if (buttons.empty()) continue;
      Widget pick = buttons.front();
      for (Widget b : buttons)
        if (!label_of(b).empty()) { pick = b; break; }
      out.push_back(pick);
    }
  }
  return out;
}

// The check box of a toggle: the button itself, or the check box inside a button that carries the click (the .gui
// files' `button_checkbox_label`: a button group around a check box and its caption).
Widget check_in(Widget w, int depth) {
  if (depth > 4 || hidden(w)) return nullptr;
  if (is_checkbox(w)) return w;
  for (Widget k : children(w))
    if (Widget found = check_in(k, depth + 1)) return found;
  return nullptr;
}

// What kind of row a widget is by itself, or nothing when it is only a container.
std::optional<Item> row_of(Widget w, const std::string& path) {
  Item item;
  item.widget = w;
  item.key = path;
  item.disabled = disabled(w);
  if (is_slider(w)) {
    item.kind = Kind::Slider;
    item.button = true;
    item.value = number_text(slider(w).value);
    return item;
  }
  if (is_dropdown(w)) {
    item.kind = Kind::Dropdown;
    item.button = true;
    item.value = dropdown_value(w);
    return item;
  }
  if (is_editbox(w)) {
    item.kind = Kind::Edit;
    item.button = true;
    item.value = raw_text(w);   // what was typed: plain text, read as it is
    return item;
  }
  if (is_button(w)) {
    item.button = true;
    if (Widget check = check_in(w, 0)) { item.kind = Kind::Toggle; item.checked = checked(check); }
    else { item.kind = Kind::Button; item.selected = pressed_in(w); }
    std::vector<std::string> texts;
    for (Widget k : children(w)) button_texts(k, 0, texts);
    if (is_text(w)) {   // a button that is itself a text widget
      std::string own = speakable(raw_text(w));
      if (!own.empty()) texts.insert(texts.begin(), std::move(own));
    }
    item.label = joined(texts);
    return item;
  }
  return std::nullopt;
}

void walk(Widget w, const std::string& path, int depth, std::vector<Item>& out) {
  if (depth > 60 || hidden(w)) return;
  if (is_slider(w)) {
    const Widget p = parent(w);
    if (p && is_scroll_area(p)) return;   // a list's own scroll bar: the mod scrolls, the player never has to
  }
  if (std::optional<Item> row = row_of(w, path)) {
    out.push_back(std::move(*row));
    return;   // nothing under a control is a row of its own
  }
  if (is_text(w)) {
    std::string t = speakable(raw_text(w));
    if (!t.empty()) {
      Item item;
      item.widget = w;
      item.label = std::move(t);
      item.key = path;
      out.push_back(std::move(item));
    }
  }
  const std::vector<Widget> kids = children(w);
  for (std::size_t i = 0; i < kids.size(); i++) walk(kids[i], path + "/" + segment(kids, i), depth + 1, out);
}

}  // namespace

std::vector<Widget> shown_children(Widget w) {
  std::vector<Widget> out;
  for (Widget k : children(w))
    if (!hidden(k)) out.push_back(k);
  return out;
}

bool is_under(Widget w, Widget ancestor) {
  int guard = 0;
  for (Widget p = w; p && guard < kMaxDepth; p = parent(p), guard++)
    if (p == ancestor) return true;
  return false;
}

bool toggle_checked(Widget control) {
  if (!is_widget(control)) return false;
  const Widget check = check_in(control, 0);
  return check && checked(check);
}

bool ends_sentence(const std::string& s) {
  if (s.empty()) return true;
  static const char* const kEnds[] = {".", "!", "?", ":", ";", ",", "\xE3\x80\x82", "\xEF\xBC\x81", "\xEF\xBC\x9F",
                                      "\xEF\xBC\x9A", "\xE3\x80\x81", "\xEF\xBC\x8C", "\xE2\x80\xA6"};
  for (const char* e : kEnds) {
    const std::string_view end(e);
    if (s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0) return true;
  }
  return false;
}

std::string speakable(const std::string& raw) {
  const core::GameText text = core::clean_game_text(raw);
  const loc::Punctuation& p = loc::current().punctuation();
  std::string out;
  for (const core::TextLine& line : text.lines) {
    if (!out.empty()) out += ends_sentence(out) ? p.words : p.sentence;
    out += line.text;
  }
  return out;
}

namespace {
// THE WINDOW OPENED LAST IS ON TOP. The game keeps each layer's windows in a fixed order (built once), and draws
// windows of one layer side by side more often than over each other, so its order says nothing of which the player
// opened last: the House window's "15 Living Members" opens the members window at a LOWER place than the House
// window's own (2026-12-20). So the windows of a layer take the places the layer's windows hold, in the order they
// were opened (those that came in the same render, as a game loaded: the game's order); everything else keeps its
// place. Known by layer and name, never by pointer; forgotten when it is hidden, so opening it again puts it on top.
// The game's two layers of views, `windows_layer` and `middle`, count as one: their windows sit side by side too,
// and a window of the lower one opened from a window of the upper one is the one in use (the culture window's
// Establish New Tradition opens `add_tradition_window` in `windows_layer` beside it, 2026-12-20).
std::string stacking_group(const std::string& layer) {
  return layer == "windows_layer" || layer == "middle" ? std::string("views") : layer;
}

void stack_by_opening(std::vector<Surface>& out) {
  static std::map<std::string, std::uint64_t> opened;
  static std::uint64_t next = 0;
  std::set<std::string> now;
  bool fresh = false;
  for (const Surface& s : out) {
    if (!s.window) continue;
    const std::string key = s.layer + "/" + s.name;
    now.insert(key);
    if (!opened.count(key)) { opened[key] = next; fresh = true; }
  }
  if (fresh) next++;
  for (auto it = opened.begin(); it != opened.end();) it = now.count(it->first) ? std::next(it) : opened.erase(it);
  std::map<std::string, std::vector<Surface*>> by_layer;
  for (Surface& s : out)
    if (s.window) by_layer[stacking_group(s.layer)].push_back(&s);
  for (auto& [group, windows] : by_layer) {
    std::vector<int> places;
    for (const Surface* s : windows) places.push_back(s->order);
    std::sort(places.begin(), places.end());
    std::stable_sort(windows.begin(), windows.end(), [](const Surface* a, const Surface* b) {
      const std::uint64_t oa = opened[a->layer + "/" + a->name], ob = opened[b->layer + "/" + b->name];
      return oa != ob ? oa < ob : a->order < b->order;
    });
    for (std::size_t i = 0; i < windows.size(); i++)
      windows[i]->order =
          windows.size() > 1 ? window_place(windows[i]->layer + "/" + windows[i]->name, places[i]) : places[i];
  }
}
}  // namespace

std::vector<Surface> surfaces() {
  std::vector<Surface> out;
  Widget r = root();
  if (!r) return out;
  const std::vector<Widget> layers = children(r);
  for (std::size_t li = 0; li < layers.size(); li++) {
    if (hidden(layers[li])) continue;
    const std::string layer_name = name(layers[li]);
    const std::vector<Widget> kids = children(layers[li]);
    for (std::size_t ci = 0; ci < kids.size(); ci++) {
      if (!has_content(kids[ci], li != 0, 0)) continue;
      Surface s;
      s.widget = kids[ci];
      s.layer = layer_name;
      s.name = segment(kids, ci);
      s.order = static_cast<int>(li) * 1000 + static_cast<int>(ci);
      s.window = is_window(kids[ci]);
      out.push_back(std::move(s));
    }
  }
  stack_by_opening(out);
  return out;
}

Surface find_surface(const std::string& layer, const std::string& surface_name) {
  for (Surface& s : surfaces())
    if (s.layer == layer && s.name == surface_name) return s;
  return {};
}

std::vector<Item> items(Widget surface) {
  std::vector<Item> out;
  if (is_widget(surface)) walk(surface, "", 0, out);
  return out;
}

Item describe(Widget control, std::string key) {
  if (std::optional<Item> row = row_of(control, key)) return std::move(*row);
  Item item;
  item.widget = control;
  item.key = std::move(key);
  item.label = is_text(control) ? speakable(raw_text(control)) : std::string();
  return item;
}

std::string path(Widget surface, Widget w) {
  std::string out;
  int guard = 0;
  while (w && w != surface) {
    const Widget p = parent(w);
    if (!p || ++guard > kMaxDepth) return {};
    const std::vector<Widget> kids = children(p);
    const auto at = std::find(kids.begin(), kids.end(), w);
    if (at == kids.end()) return {};
    out = "/" + segment(kids, static_cast<std::size_t>(at - kids.begin())) + out;
    w = p;
  }
  return w ? out : std::string();
}

Widget resolve(Widget surface, const std::string& key) {
  Widget w = is_widget(surface) ? surface : nullptr;
  std::size_t at = 0;
  while (w && at < key.size()) {
    if (key[at] != '/') return nullptr;
    const std::size_t end = std::min(key.find('/', at + 1), key.size());
    const std::string_view want(key.data() + at + 1, end - at - 1);
    const std::vector<Widget> kids = children(w);
    w = nullptr;
    for (std::size_t i = 0; i < kids.size() && !w; i++)
      if (segment(kids, i) == want) w = kids[i];
    at = end;
  }
  return w;
}

Widget find(Widget w, std::string_view wanted) {
  for (Widget k : children(w)) {
    if (hidden(k)) continue;
    if (name(k) == wanted) return k;
    if (Widget below = find(k, wanted)) return below;
  }
  return nullptr;
}

Widget find_any(Widget w, std::string_view wanted) {
  for (Widget k : children(w)) {
    if (name(k) == wanted) return k;
    if (Widget below = find_any(k, wanted)) return below;
  }
  return nullptr;
}

Kept keep(Widget w) { return w ? Kept{w, class_key(w), name(w)} : Kept{}; }

Widget still(const Kept& k) {
  if (!k.w || !is_widget(k.w) || class_key(k.w) != k.cls || name(k.w) != k.name) return nullptr;
  return k.w;
}

std::vector<Widget> texts_under(Widget w) { return all_where(w, [](Widget x) { return is_text(x); }); }

std::vector<Widget> named_under(Widget w, std::string_view wanted) {
  return all_where(w, [wanted](Widget x) { return name(x) == wanted; });
}

bool is_portrait(Widget w) { return class_name(w) == "CGuiPortraitButton"; }

bool is_coat_of_arms(Widget w) { return class_name(w) == "CPdxGuiButtonGroup" && find(w, "coa_overlay"); }

bool is_portrait_or_coat(Widget w) { return is_portrait(w) || is_coat_of_arms(w); }

std::vector<Widget> portraits_under(Widget w) { return all_where(w, [](Widget x) { return is_portrait(x); }); }

std::string text_named(Widget under, std::string_view wanted) {
  const Widget w = under ? find(under, wanted) : nullptr;
  return w && is_text(w) ? speakable(raw_text(w)) : std::string();
}

std::string text_named_any(Widget under, std::string_view wanted) {
  const Widget w = under ? find_any(under, wanted) : nullptr;
  return w && is_text(w) ? speakable(raw_text(w)) : std::string();
}

std::vector<Widget> entry_buttons(Widget list) {
  std::vector<Widget> out;
  if (!list) return out;
  for (Widget entry : shown_children(list))
    if (Widget b = first_where(entry, [](Widget w) { return is_button(w); })) out.push_back(b);
  return out;
}

std::string label_of(Widget w) {
  std::vector<std::string> texts;
  if (is_widget(w)) button_texts(w, 0, texts);
  return joined(texts);
}

std::string dropdown_value(Widget dropdown) {
  std::vector<std::string> texts;
  for (Widget k : children(dropdown))
    if (!is_scroll_area(k)) button_texts(k, 0, texts);   // everything but the list: the option showing
  return joined(texts);
}

std::vector<Option> dropdown_options(Widget dropdown) {
  std::vector<Option> out;
  if (!is_widget(dropdown) || !is_dropdown(dropdown) || !dropdown_expanded(dropdown)) return out;
  for (Widget row : dropdown_rows(dropdown)) out.push_back({label_of(row), disabled(row)});
  return out;
}

bool dropdown_pick(Widget dropdown, int index) {
  if (!is_widget(dropdown) || !is_dropdown(dropdown) || !dropdown_expanded(dropdown) || index < 0) return false;
  const std::vector<Widget> rows = dropdown_rows(dropdown);
  if (static_cast<std::size_t>(index) >= rows.size() || disabled(rows[static_cast<std::size_t>(index)])) return false;
  select_dropdown(dropdown, rows[static_cast<std::size_t>(index)], index);
  return true;
}

void scroll_into_view(Widget w) {
  if (!is_widget(w)) return;
  int guard = 0;
  for (Widget p = parent(w); p && guard < kMaxDepth; p = parent(p), guard++)
    if (is_scroll_area(p)) scroll_to(p, w);
}

void scroll_grid_to(Widget grid, int index, int count) {
  if (!is_widget(grid) || !is_grid(grid) || count <= 0 || index < 0 || index >= count) return;
  const int columns = std::max(1, grid_columns(grid));
  const int rows = (count + columns - 1) / columns, row = index / columns;
  int guard = 0;
  for (Widget p = parent(grid); p && guard < kMaxDepth; p = parent(p), guard++) {
    if (!is_scroll_area(p)) continue;
    Widget bar = nullptr;
    for (Widget k : children(p)) {
      if (hidden(k) || !is_slider(k)) continue;
      if (!bar || name(k) == "vertical_scrollbar") bar = k;
    }
    if (!bar) return;
    // With the bar at this share of its range, the row sits at the same share of the way down the view: the first
    // row at the top, the last at the bottom, every row whole.
    const SliderRange r = slider(bar);
    const float share = rows > 1 ? static_cast<float>(row) / static_cast<float>(rows - 1) : 0.0f;
    set_slider(bar, r.min + (r.max - r.min) * share);
    return;
  }
}

void scroll_grid_centre(Widget grid, int index, int count) {
  if (!is_widget(grid) || !is_grid(grid) || count <= 0 || index < 0 || index >= count) return;
  const int columns = std::max(1, grid_columns(grid));
  const int rows = (count + columns - 1) / columns, row = index / columns;
  // the rows in view: those the grid has built, less the one cut at an edge
  int lo = -1, hi = -1;
  for (const GridItem& i : grid_items(grid)) {
    if (lo < 0 || i.row < lo) lo = i.row;
    if (hi < 0 || i.row > hi) hi = i.row;
  }
  const int in_view = lo < 0 ? 1 : std::max(1, hi - lo);
  if (rows <= in_view) return;
  const int top = std::clamp(row - in_view / 2, 0, rows - in_view);
  int guard = 0;
  for (Widget p = parent(grid); p && guard < kMaxDepth; p = parent(p), guard++) {
    if (!is_scroll_area(p)) continue;
    Widget bar = nullptr;
    for (Widget k : children(p)) {
      if (hidden(k) || !is_slider(k)) continue;
      if (!bar || name(k) == "vertical_scrollbar") bar = k;
    }
    if (!bar) return;
    // the bar's range runs from the first row at the top of the view to the last at its bottom
    const SliderRange r = slider(bar);
    const float share = static_cast<float>(top) / static_cast<float>(rows - in_view);
    set_slider(bar, r.min + (r.max - r.min) * share);
    return;
  }
}

}  // namespace ck3::game
