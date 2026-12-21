#include "app/snapshot.h"

#include <cstdio>
#include <string_view>
#include <unordered_map>

#include "core/json.h"
#include "game/answers_json.h"
#include "game/character_list.h"
#include "game/gui.h"
#include "game/record.h"
#include "game/rules.h"
#include "game/text.h"

namespace ck3::app::snapshot {
namespace {

using core::Json;
using game::answers::boolean;
using game::answers::number;

// The kinds of widget, one letter each, as the replay reads them back (tests/replay/fake_game.cpp).
std::string kinds_of(game::Widget w) {
  std::string k;
  if (game::is_text(w)) k += 't';
  if (game::is_button(w)) k += 'b';
  if (game::is_window(w)) k += 'w';
  if (game::is_checkbox(w)) k += 'c';
  if (game::is_slider(w)) k += 's';
  if (game::is_scroll_area(w)) k += 'a';
  if (game::is_dropdown(w)) k += 'd';
  if (game::is_editbox(w)) k += 'e';
  if (game::is_grid(w)) k += 'g';
  return k;
}

struct Tree {
  std::vector<game::Widget> widgets;                 // by id: depth first from the root, the root 0
  std::unordered_map<const void*, int> ids;
  void add(game::Widget w, int depth) {
    if (!w || depth > game::kMaxDepth || ids.count(w)) return;
    ids.emplace(w, static_cast<int>(widgets.size()));
    widgets.push_back(w);
    for (game::Widget k : game::children(w)) add(k, depth + 1);
  }
};

Json widget_json(game::Widget w, const Tree& tree) {
  Json o = Json::make_object();
  auto put = [&o](const char* key, Json v) { o.object.emplace_back(key, std::move(v)); };
  put("c", Json::make_string(game::class_name(w)));
  if (std::string n = game::name(w); !n.empty()) put("n", Json::make_string(std::move(n)));
  if (game::hidden(w)) put("h", boolean(true));
  if (game::disabled(w)) put("d", boolean(true));
  if (game::mouse_through(w)) put("m", boolean(true));
  const std::string k = kinds_of(w);
  if (!k.empty()) put("k", Json::make_string(k));
  if (k.find('t') != std::string::npos) put("t", Json::make_string(game::raw_text(w)));
  if (k.find('c') != std::string::npos) put("ck", boolean(game::checked(w)));
  if (k.find('s') != std::string::npos) {
    const game::SliderRange r = game::slider(w);
    Json a = Json::make_array();
    for (float v : {r.value, r.min, r.max, r.step}) a.array.push_back(number(v));
    put("sl", std::move(a));
  }
  if (k.find('d') != std::string::npos) {
    put("dx", boolean(game::dropdown_expanded(w)));
    put("ds", number(game::dropdown_selected(w)));
  }
  if (k.find('e') != std::string::npos) put("ec", number(game::edit_caret(w)));
  if (k.find('b') != std::string::npos) {
    if (const std::optional<bool> in = game::pressed_in(w)) put("pi", boolean(*in));
  }
  // a button's frame, and an icon's (a skill's picture)
  if (const std::optional<int> f = game::frame(w)) put("fr", number(*f));
  if (k.find('g') != std::string::npos) {
    put("gc", number(game::grid_columns(w)));
    Json items = Json::make_array();
    for (const game::GridItem& gi : game::grid_items(w)) {
      const auto id = tree.ids.find(gi.widget);
      if (id == tree.ids.end()) continue;
      Json t = Json::make_array();
      t.array.push_back(number(gi.column));
      t.array.push_back(number(gi.row));
      t.array.push_back(number(id->second));
      items.array.push_back(std::move(t));
    }
    put("gi", std::move(items));
  }
  Json kids = Json::make_array();
  for (game::Widget c : game::children(w))
    if (const auto id = tree.ids.find(c); id != tree.ids.end()) kids.array.push_back(number(id->second));
  if (!kids.array.empty()) put("ch", std::move(kids));
  return o;
}

Json strings(const std::vector<std::string>& v) { return game::answers::to_json(v); }

}  // namespace

void begin() { game::record::start(); }

bool recording() { return game::record::on(); }

std::string write(const std::string& path, const ModState& mod) {
  if (!game::record::on()) return "no snapshot was begun (`core snapshot begin` first)";
  Tree tree;
  tree.add(game::root(), 0);
  if (tree.widgets.empty()) return "the game has no interface to read";

  // The answers the game gave, about what they were asked about: a widget by its id, a character by its id. An
  // answer about a widget that is gone is left out.
  std::unordered_map<const void*, std::string> characters;
  const std::vector<game::record::Answer> answers = game::record::answers();
  for (const game::record::Answer& a : answers)
    if (a.fn == "lists.character" && a.about) characters[a.about] = a.arg;
  Json recorded = Json::make_array();
  for (const game::record::Answer& a : answers) {
    Json o = Json::make_object();
    o.object.emplace_back("fn", Json::make_string(a.fn));
    if (a.about && a.fn != "lists.character") {   // asked by id alone: its object is what it answers
      if (const auto w = tree.ids.find(a.about); w != tree.ids.end()) o.object.emplace_back("w", number(w->second));
      else if (const auto c = characters.find(a.about); c != characters.end())
        o.object.emplace_back("ch", Json::make_string(c->second));
      else continue;
    }
    o.object.emplace_back("arg", Json::make_string(a.arg));
    o.object.emplace_back("r", a.result);
    recorded.array.push_back(std::move(o));
  }
  // What the game says of itself and the replay needs whether or not this render asked it.
  auto proactive = [&recorded](const char* fn, Json result) {
    Json o = Json::make_object();
    o.object.emplace_back("fn", Json::make_string(fn));
    o.object.emplace_back("arg", Json::make_string(""));
    o.object.emplace_back("r", std::move(result));
    recorded.array.push_back(std::move(o));
  };
  proactive("text.available", boolean(game::text::available()));
  proactive("lists.available", boolean(game::character_list::available()));
  proactive("rules.ready", boolean(game::rules::ready()));

  Json root = Json::make_object();
  root.object.emplace_back("format", number(1));
  root.object.emplace_back("frame_counter", number(game::frame_counter()));
  const game::Widget focused = game::focused();
  const auto focused_id = focused ? tree.ids.find(focused) : tree.ids.end();
  root.object.emplace_back("focused", focused_id != tree.ids.end() ? number(focused_id->second) : Json{});
  Json mod_json = Json::make_object();
  mod_json.object.emplace_back("language", Json::make_string(mod.language));
  mod_json.object.emplace_back("map_place", Json::make_string(mod.map_place));
  mod_json.object.emplace_back("screens", strings(mod.screens));
  mod_json.object.emplace_back("current", Json::make_string(mod.current));
  mod_json.object.emplace_back("focused_row", Json::make_string(mod.focused_row));
  mod_json.object.emplace_back("mod_screens", strings(mod.mod_screens));
  mod_json.object.emplace_back("settings_screen", Json::make_string(mod.settings_screen));
  mod_json.object.emplace_back("settings", Json::make_string(mod.settings));
  root.object.emplace_back("mod", std::move(mod_json));
  Json widgets = Json::make_array();
  widgets.array.reserve(tree.widgets.size());
  for (game::Widget w : tree.widgets) widgets.array.push_back(widget_json(w, tree));
  root.object.emplace_back("widgets", std::move(widgets));
  root.object.emplace_back("answers", std::move(recorded));
  root.object.emplace_back("reading", Json::make_string(mod.reading));
  game::record::stop();

  const std::string text = core::write_json_compact(root);
  std::FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return "cannot write " + path;
  const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
  std::fclose(f);
  return ok ? std::string() : "could not write all of " + path;
}

}  // namespace ck3::app::snapshot
