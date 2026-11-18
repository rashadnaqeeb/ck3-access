#include "game/scan.h"

#include "core/game_text.h"
#include "core/loc.h"

namespace ck3::game {
namespace {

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

void walk(Widget w, const std::string& path, int depth, std::vector<Item>& out) {
  if (depth > 60 || hidden(w)) return;
  if (is_button(w)) {
    Item item;
    item.widget = w;
    item.button = true;
    item.disabled = disabled(w);
    item.key = path;
    std::vector<std::string> texts;
    for (Widget k : children(w)) button_texts(k, 0, texts);
    if (is_text(w)) {   // a button that is itself a text widget
      std::string own = speakable(raw_text(w));
      if (!own.empty()) texts.insert(texts.begin(), std::move(own));
    }
    const std::string& sep = loc::current().punctuation().list;
    for (const std::string& t : texts) item.label += (item.label.empty() ? "" : sep) + t;
    out.push_back(std::move(item));
    return;   // nothing under a button is a row of its own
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

}  // namespace ck3::game
