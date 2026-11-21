#include "app/hud_rows.h"
#include "game/record.h"

#include <chrono>
#include <functional>
#include <unordered_map>

#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/loc.h"
#include "core/message_builder.h"
#include "game/text.h"

namespace ck3::app::hud_rows {
namespace {

bool is_layout(game::Widget w) {
  const std::string c = game::class_name(w);
  return c == "CPdxGuiHBoxLayout" || c == "CPdxGuiVBoxLayout" || c == "CPdxGuiFlowContainer" ||
         c == "CPdxGuiContainer";
}

bool has_text(game::Widget w) {
  return game::first_where(w, [](game::Widget x) { return game::is_text(x) && !game::raw_text(x).empty(); }) != nullptr;
}

// The resources: the outermost widgets under `resources` that are not layouts and show a text.
void collect(game::Widget w, std::vector<game::Widget>& out, int depth = 0) {
  if (depth > 12) return;
  for (game::Widget k : game::shown_children(w)) {
    if (is_layout(k)) collect(k, out, depth + 1);
    else if (has_text(k)) out.push_back(k);
  }
}

// Up to the first colon (either width), trimmed: "Total Soldiers: 684/684" -> "Total Soldiers".
std::string before_colon(const std::string& line) {
  std::size_t at = line.find(':');
  const std::size_t wide = line.find("\xEF\xBC\x9A");   // U+FF1A
  if (wide != std::string::npos && (at == std::string::npos || wide < at)) at = wide;
  std::string s = at == std::string::npos ? line : line.substr(0, at);
  while (!s.empty() && s.back() == ' ') s.pop_back();
  return s;
}

}  // namespace

std::string engine(const std::string& expression) {
  struct Entry { std::string text; std::chrono::steady_clock::time_point at; int generation; };
  static std::unordered_map<std::string, Entry> cache;
  // A second, each expression a little longer or shorter, and at most three asked again in one frame (each takes
  // the game-state lock: the hub's all due together were a 1.5 ms tick every second). One never asked, or one a
  // recording needs, is asked at once.
  static int budget_frame = -1, budget_used = 0;
  if (budget_frame != current_frame()) { budget_frame = current_frame(); budget_used = 0; }
  const auto now = std::chrono::steady_clock::now();
  auto it = cache.find(expression);
  const auto lifetime = std::chrono::milliseconds(800 + std::hash<std::string>{}(expression) % 400);
  if (it != cache.end() && it->second.generation == game::record::generation() &&
      (now - it->second.at < lifetime || budget_used >= 3))
    return it->second.text;
  if (it != cache.end()) ++budget_used;
  std::string text = core::plain_game_text(game::text::evaluate(expression));
  cache[expression] = {text, now, game::record::generation()};
  return text;
}

game::Surface part(const char* layer, const char* name) { return showing(layer, name); }
game::Surface part(const char* layer, const char* name, Parts& parts) { return parts.surface(layer, name); }

void add_tip_row(core::GraphBuilder& b, ItemNodes& nodes, const game::Surface& surface, game::Widget w,
                 const std::string& prefix, const Wrap& wrap) {
  // What carries the tooltip: the first shown child that is no layout and no text (a button, or the widget a
  // `tooltipwidget` hangs on), else the widget itself.
  game::Widget holder = w;
  for (game::Widget k : game::shown_children(w))
    if (!is_layout(k) && !game::is_text(k)) { holder = k; break; }
  const std::string key = game::path(surface.widget, holder);
  const std::string first = nodes.tip_line(key, holder, current_frame());
  std::string name;
  if (const std::string n = game::name(w); !n.empty() && !game::localize("game_concept_" + n).empty())
    name = engine("game_concept_" + n);   // the text engine answers a key it does not know with the key itself
  if (name.empty()) name = before_colon(first);
  core::MessageBuilder label;
  label.list_item().fragment(name);
  for (const game::Item& t : game::items(w))
    if (!t.button && !t.label.empty() && t.label != name) label.list_item().fragment(t.label);
  game::Item item;
  item.widget = holder;
  item.button = game::is_button(holder);
  item.kind = item.button ? game::Kind::Button : game::Kind::Text;
  item.disabled = item.button && game::disabled(holder);
  item.key = key;
  RowExtras extras;
  extras.tooltip_from = holder;
  extras.named_from = first;
  const std::string spoken = label.build();
  if (spoken.empty()) return;
  core::NodeVtablePtr vt = nodes.node(surface, item, spoken, extras);
  b.add_item(ItemNodes::id(item, prefix), wrap ? wrap(vt) : vt);
}

bool add_resources(core::GraphBuilder& b, ItemNodes& nodes, Parts& parts, const std::string& prefix, const Wrap& wrap) {
  const game::Surface top = part("hud_layer", "ingame_topbar", parts);
  if (!game::is_widget(top.widget)) return false;
  const game::Widget resources = parts.find(top.widget, "resources");
  if (!resources) return false;
  std::vector<game::Widget> found;
  collect(resources, found);
  for (game::Widget r : found) add_tip_row(b, nodes, top, r, prefix, wrap);
  return true;
}

void add_in_progress(core::GraphBuilder& b, ItemNodes& nodes, Parts& parts, const std::string& prefix, const Wrap& wrap) {
  const game::Surface bar = part("bottom", "bottom_bar", parts);
  const game::Widget systems = game::is_widget(bar.widget) ? parts.find(bar.widget, "in_progress_systems") : nullptr;
  bool any = false;
  if (systems) {
    const std::vector<game::Item> items = game::items(systems);
    for (std::size_t i = 0; i < items.size(); i++) {
      std::string label = nodes.label(items, i, current_frame());
      if (label.empty() || captions::is_caption(items, i)) continue;
      game::Item item = items[i];
      item.key = game::path(bar.widget, item.widget);
      // A scheme shows only its chance ("20%"), a war its score: what it is, is its tooltip's first line.
      if (label.find_first_not_of("+-0123456789.,% ") == std::string::npos) {
        // (its first line may be only a heading, "Scheme:", with the name on the next)
        const std::vector<std::string>& lines = nodes.tip_lines(item.key, item.widget, current_frame());
        if (!lines.empty()) {
          core::MessageBuilder m;
          m.list_item().fragment(lines[0]);
          if (lines.size() > 1 && !lines[0].empty() && lines[0].back() == ':') m.fragment(lines[1]);
          m.list_item().fragment(label);
          label = m.build();
        }
      }
      core::NodeVtablePtr vt = nodes.node(bar, item, label);
      b.add_item(ItemNodes::id(item, prefix), wrap ? wrap(vt) : vt);
      any = true;
    }
  }
  if (!any) b.add_label(core::ControlId::structural(core::Key(prefix + "nothing")), [] { return loc::text("hub.nothing_in_progress"); });
}

}  // namespace ck3::app::hud_rows
