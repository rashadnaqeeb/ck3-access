// The replay's stand-in game (fake_game.h): src/game's functions answered from a snapshot.
#include "replay/fake_game.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <unordered_set>

#include "game/answers_json.h"
#include "game/audio.h"
#include "game/character_list.h"
#include "game/frontend.h"
#include "game/gui.h"
#include "game/hud.h"
#include "game/views.h"
#include "game/keys.h"
#include "game/map.h"
#include "game/memories.h"
#include "game/rules.h"
#include "game/scan.h"
#include "game/text.h"
#include "game/toasts.h"

namespace ck3::replay {
namespace {

World g_world;

FakeWidget* fw(const void* w) { return static_cast<FakeWidget*>(const_cast<void*>(w)); }

std::string about_widget(const void* w) { return w ? "w" + std::to_string(fw(w)->id) : std::string(); }

// The recorded answer, or null (written down as missing).
const core::Json* asked(const std::string& fn, const std::string& about, const std::string& arg) {
  const auto it = g_world.answers.find(fn + "|" + about + "|" + arg);
  if (it != g_world.answers.end()) return &it->second;
  std::string what = fn;
  if (!about.empty()) what += " about " + (about[0] == 'w' ? path_of(g_world.widgets[std::stoul(about.substr(1))].get()) : about);
  if (!arg.empty()) what += " (" + arg + ")";
  g_world.missing.push_back(what);
  return nullptr;
}

template <class T>
T answer_of(const std::string& fn, const std::string& about, const std::string& arg, T fallback = T{}) {
  const core::Json* j = asked(fn, about, arg);
  return j ? game::answers::from_json<T>(*j) : fallback;
}

std::string text_answer(const std::string& fn, const std::string& about, const std::string& arg) {
  const core::Json* j = asked(fn, about, arg);
  if (!j) return "[not recorded: " + fn + "]";
  return game::answers::from_json<std::string>(*j);
}

void call(std::string what) { g_world.calls.push_back(std::move(what)); }

}  // namespace

World& world() { return g_world; }

std::string path_of(const void* widget) {
  std::string out;
  for (const FakeWidget* w = fw(widget); w && w->parent; w = w->parent) {
    std::string part = w->name;
    if (part.empty()) {
      int index = 0;
      for (const FakeWidget* s : w->parent->children) {
        if (s == w) break;
        if (s->cls == w->cls) ++index;
      }
      part = w->cls + "#" + std::to_string(index);
    }
    out = "/" + part + out;
  }
  return out.empty() ? "/" : out;
}

bool load(const std::string& path, std::string& error) {
  std::ifstream in(path, std::ios::binary);
  if (!in) { error = "cannot read " + path; return false; }
  std::stringstream ss;
  ss << in.rdbuf();
  core::Json root;
  if (!core::parse_json(ss.str(), root, error)) return false;
  const core::Json* widgets = root.get("widgets");
  if (!widgets || widgets->array.empty()) { error = "no widgets in " + path; return false; }
  using game::answers::bool_of;
  using game::answers::number_of;
  using game::answers::string_of;
  g_world = World{};
  for (std::size_t i = 0; i < widgets->array.size(); ++i) {
    auto w = std::make_unique<FakeWidget>();
    w->id = static_cast<int>(i);
    g_world.all.insert(w.get());
    g_world.widgets.push_back(std::move(w));
  }
  for (std::size_t i = 0; i < widgets->array.size(); ++i) {
    const core::Json& j = widgets->array[i];
    FakeWidget& w = *g_world.widgets[i];
    w.cls = string_of(j.get("c"));
    w.name = string_of(j.get("n"));
    w.kinds = string_of(j.get("k"));
    w.text = string_of(j.get("t"));
    w.hidden = bool_of(j.get("h"));
    w.disabled = bool_of(j.get("d"));
    w.mouse_through = bool_of(j.get("m"));
    w.checked = bool_of(j.get("ck"));
    if (const core::Json* sl = j.get("sl"))
      for (std::size_t k = 0; k < 4 && k < sl->array.size(); ++k) w.slider[k] = static_cast<float>(number_of(&sl->array[k]));
    w.expanded = bool_of(j.get("dx"));
    w.selected = static_cast<int>(number_of(j.get("ds")));
    w.caret = static_cast<int>(number_of(j.get("ec")));
    if (const core::Json* pi = j.get("pi")) w.pressed_in = bool_of(pi);
    if (const core::Json* fr = j.get("fr")) w.frame = static_cast<int>(number_of(fr));
    w.grid_columns = static_cast<int>(number_of(j.get("gc")));
    if (const core::Json* gi = j.get("gi"))
      for (const core::Json& t : gi->array)
        if (t.array.size() == 3)
          w.grid_items.push_back({static_cast<int>(number_of(&t.array[0])), static_cast<int>(number_of(&t.array[1])),
                                  static_cast<int>(number_of(&t.array[2]))});
    if (const core::Json* ch = j.get("ch"))
      for (const core::Json& c : ch->array) {
        const auto k = static_cast<std::size_t>(number_of(&c));
        if (k >= g_world.widgets.size()) continue;
        w.children.push_back(g_world.widgets[k].get());
        g_world.widgets[k]->parent = &w;
      }
  }
  if (const core::Json* f = root.get("focused"); f && f->type == core::Json::Type::Number) {
    const auto k = static_cast<std::size_t>(f->number);
    if (k < g_world.widgets.size()) g_world.focused = g_world.widgets[k].get();
  }
  g_world.frame = static_cast<int>(number_of(root.get("frame_counter")));
  if (const core::Json* answers = root.get("answers"))
    for (const core::Json& a : answers->array) {
      std::string about;
      const std::string fn = string_of(a.get("fn"));
      if (const core::Json* w = a.get("w")) about = "w" + std::to_string(static_cast<long long>(number_of(w)));
      else if (const core::Json* c = a.get("ch"); c && fn != "lists.character") about = "c" + string_of(c);
      // (lists.character is asked by id alone: what it is about is the character it names, its arg)
      const core::Json* r = a.get("r");
      g_world.answers[string_of(a.get("fn")) + "|" + about + "|" + string_of(a.get("arg"))] = r ? *r : core::Json{};
    }
  if (const core::Json* m = root.get("mod")) g_world.mod = *m;
  g_world.reading = string_of(root.get("reading"));
  return true;
}

namespace {
FakeWidget* first_named(FakeWidget* from, const std::string& name) {
  std::vector<FakeWidget*> look{from};
  for (std::size_t i = 0; i < look.size(); ++i) {
    if (i > 0 && look[i]->name == name) return look[i];
    for (FakeWidget* k : look[i]->children) look.push_back(k);
  }
  return nullptr;
}
FakeWidget* make(FakeWidget* parent, std::string cls, std::string kinds) {
  auto w = std::make_unique<FakeWidget>();
  w->id = static_cast<int>(g_world.widgets.size());
  w->cls = std::move(cls);
  w->kinds = std::move(kinds);
  w->parent = parent;
  parent->children.push_back(w.get());
  g_world.all.insert(w.get());
  g_world.widgets.push_back(std::move(w));
  return g_world.widgets.back().get();
}
// "a/b": every `b` under the first `a` (a window often has hidden copies of a part); "b": every `b`.
std::vector<FakeWidget*> named_path(const std::string& path) {
  FakeWidget* from = g_world.widgets.empty() ? nullptr : g_world.widgets[0].get();
  std::string last = path;
  if (const std::size_t slash = path.rfind('/'); slash != std::string::npos) {
    std::stringstream ss(path.substr(0, slash));
    for (std::string seg; from && std::getline(ss, seg, '/');) from = first_named(from, seg);
    last = path.substr(slash + 1);
  }
  std::vector<FakeWidget*> out, look;
  if (from) look.push_back(from);
  for (std::size_t i = 0; i < look.size(); ++i) {
    if (i > 0 && look[i]->name == last) out.push_back(look[i]);
    for (FakeWidget* k : look[i]->children) look.push_back(k);
  }
  return out;
}

}  // namespace

bool mutate(const std::string& spec, std::string& error) {
  std::stringstream steps(spec);
  std::string step;
  while (std::getline(steps, step, ',')) {
    std::vector<std::string> part;
    std::stringstream fields(step);
    for (std::string f; std::getline(fields, f, ':');) part.push_back(f);
    const std::vector<FakeWidget*> found = part.size() >= 2 ? named_path(part[1]) : std::vector<FakeWidget*>{};
    if (found.empty()) { error = "--mod: no widget for \"" + step + "\""; return false; }
    for (FakeWidget* w : found) {
      if (part[0] == "rename" && part.size() == 3) {
        w->name = part[2];
      } else if (part[0] == "remove" && part.size() == 2 && w->parent) {
        auto& kids = w->parent->children;
        kids.erase(std::find(kids.begin(), kids.end(), w));
        w->parent = nullptr;   // out of the tree: no search reaches it
      } else if (part[0] == "add" && part.size() == 3) {
        FakeWidget* button = make(w, "CPdxGuiPushButton", "b");
        make(button, "CPdxGuiText", "t")->text = part[2];
        break;   // the first only
      } else {
        error = "--mod: cannot do \"" + step + "\"";
        return false;
      }
    }
  }
  return true;
}

}  // namespace ck3::replay

// ---------------------------------------------------------------------------------------------------------------
// src/game, answered from the snapshot

namespace ck3::game {

using replay::FakeWidget;
using replay::g_world;
using replay::fw;

bool init(const Services*, std::string*) { return true; }
bool ready() { return true; }
int frame_counter() { return g_world.frame & 0xffff; }
bool frame_passed_since(int then) { return frame_counter() != then; }

Widget root() { return g_world.widgets.empty() ? nullptr : g_world.widgets[0].get(); }
// Every widget of a snapshot lives as long as the replay.
bool is_widget(Widget w) { return w && g_world.all.count(fw(w)) != 0; }
std::string class_name(Widget w) { return w ? fw(w)->cls : std::string(); }
const void* class_key(Widget w) {
  static std::unordered_set<std::string> classes;   // one pointer per class, as the game's
  return is_widget(w) ? &*classes.insert(fw(w)->cls).first : nullptr;   // null for what is no widget, as the game's
}
std::string name(Widget w) { return w ? fw(w)->name : std::string(); }
bool hidden(Widget w) { return w && fw(w)->hidden; }
bool disabled(Widget w) { return w && fw(w)->disabled; }
bool mouse_through(Widget w) { return w && fw(w)->mouse_through; }
std::vector<Widget> children(Widget w) {
  std::vector<Widget> out;
  if (w)
    for (FakeWidget* k : fw(w)->children) out.push_back(k);
  return out;
}
Widget parent(Widget w) { return w ? fw(w)->parent : nullptr; }
bool is_text(Widget w) { return w && fw(w)->is('t'); }
bool is_button(Widget w) { return w && fw(w)->is('b'); }
bool is_window(Widget w) { return w && fw(w)->is('w'); }
std::string raw_text(Widget w) { return w && fw(w)->is('t') ? fw(w)->text : std::string(); }
bool is_checkbox(Widget w) { return w && fw(w)->is('c'); }
bool checked(Widget w) { return w && fw(w)->checked; }
bool is_slider(Widget w) { return w && fw(w)->is('s'); }
SliderRange slider(Widget w) {
  if (!w) return {};
  const float* s = fw(w)->slider;
  return {s[0], s[1], s[2], s[3]};
}
bool is_scroll_area(Widget w) { return w && fw(w)->is('a'); }
bool is_dropdown(Widget w) { return w && fw(w)->is('d'); }
bool dropdown_expanded(Widget w) { return w && fw(w)->expanded; }
int dropdown_selected(Widget w) { return w ? fw(w)->selected : 0; }
bool is_editbox(Widget w) { return w && fw(w)->is('e'); }
int edit_caret(Widget w) { return w ? fw(w)->caret : 0; }
Widget focused() { return g_world.focused; }
void focus(Widget w) { replay::call("focus " + replay::path_of(w)); }
void unfocus() { replay::call("unfocus"); }
bool run_shortcut(int key_code, unsigned modifiers) {
  replay::call("shortcut " + std::to_string(key_code) + " modifiers " + std::to_string(modifiers));
  return false;
}
bool is_grid(Widget w) { return w && fw(w)->is('g'); }
int grid_columns(Widget w) { return w ? fw(w)->grid_columns : 0; }
bool build_whole(Widget) { return false; }   // a snapshot is taken with the grid already whole
std::vector<GridItem> grid_items(Widget grid) {
  std::vector<GridItem> out;
  if (!grid) return out;
  for (const FakeWidget::Slot& s : fw(grid)->grid_items)
    if (s.widget >= 0 && static_cast<std::size_t>(s.widget) < g_world.widgets.size())
      out.push_back({s.column, s.row, g_world.widgets[static_cast<std::size_t>(s.widget)].get()});
  return out;
}
int window_place(const std::string& window, int computed) {
  return replay::answer_of<int>("scan.window_place", "", window, computed);
}

std::optional<std::pair<int, int>> grid_extent(Widget grid) {
  const std::pair<int, int> e = replay::answer_of<std::pair<int, int>>("gui.grid_extent", replay::about_widget(grid), "", {-1, -1});
  if (e.first < 0) return std::nullopt;
  return e;
}
std::optional<bool> pressed_in(Widget w) { return w ? fw(w)->pressed_in : std::nullopt; }
std::optional<int> frame(Widget w) { return w ? fw(w)->frame : std::nullopt; }
std::pair<int, int> screen_position(Widget w) {
  return replay::answer_of<std::pair<int, int>>("gui.screen_position", replay::about_widget(w), "", {-1, -1});
}

void set_slider(Widget s, float value) { replay::call("set_slider " + replay::path_of(s) + " " + std::to_string(value)); }
void toggle_dropdown(Widget d) { replay::call("toggle_dropdown " + replay::path_of(d)); }
void select_dropdown(Widget d, Widget, int index) {
  replay::call("select_dropdown " + replay::path_of(d) + " " + std::to_string(index));
}
void scroll_to(Widget area, Widget target) { replay::call("scroll_to " + replay::path_of(area) + " " + replay::path_of(target)); }

std::string localize(std::string_view key) {
  if (key.empty()) return {};
  return replay::text_answer("gui.localize", "", std::string(key));
}
bool screenshot(const std::string&) { return false; }
void click(Widget button) { replay::call("click " + replay::path_of(button)); }
void right_click(Widget button) { replay::call("right_click " + replay::path_of(button)); }
bool click_tag(Widget text, std::string_view tag) {
  replay::call("click_tag " + replay::path_of(text) + " " + std::string(tag));
  return true;
}

bool open_tag(std::string_view tag) {
  replay::call("open_tag " + std::string(tag));
  return true;
}
bool trigger_state(Widget w, std::string_view state) {
  replay::call("trigger_state " + replay::path_of(w) + " " + std::string(state));
  return true;
}
std::string tooltip(Widget w) { return replay::text_answer("gui.tooltip", replay::about_widget(w), ""); }
std::string link_tooltip(Widget near, const std::string& tag) {
  return replay::text_answer("gui.link_tooltip", replay::about_widget(near), tag);
}
TooltipText tooltip_with_links(Widget w) {
  return replay::answer_of<TooltipText>("gui.tooltip_with_links", replay::about_widget(w), "");
}
TooltipText link_tooltip_with_links(Widget near, const std::string& tag) {
  return replay::answer_of<TooltipText>("gui.link_tooltip_with_links", replay::about_widget(near), tag);
}
TooltipText format_link_tooltip_with_links(Widget text, const std::string& tag) {
  return replay::answer_of<TooltipText>("gui.format_link_tooltip_with_links", replay::about_widget(text), tag);
}
std::string format_link_tooltip(Widget text, const std::string& tag) {
  return replay::text_answer("gui.format_link_tooltip", replay::about_widget(text), tag);
}
std::vector<std::string> text_tags(Widget text) {
  return replay::answer_of<std::vector<std::string>>("gui.text_tags", replay::about_widget(text), "");
}

// ---- the session's part of the HUD (hud_session.cpp) ----
namespace views {
// A snapshot from before the views were asked has no answer: the screens find their windows by name, as they did.
std::optional<std::vector<Widget>> windows(std::string_view id) {
  // recorded about each window itself (true), or about nothing (false: none; null: the game could not say)
  const std::string tail = "|" + std::string(id);
  bool asked_at_all = false;
  std::optional<std::vector<Widget>> out;
  for (const auto& [key, value] : g_world.answers) {
    if (key.rfind("views.window|", 0) != 0 || key.size() < tail.size() || key.compare(key.size() - tail.size(), tail.size(), tail) != 0)
      continue;
    asked_at_all = true;
    const std::string about = key.substr(13, key.size() - 13 - tail.size());
    if (value.type != core::Json::Type::Bool) continue;
    if (!out) out.emplace();
    if (!value.boolean || about.size() < 2 || about[0] != 'w') continue;
    const std::size_t n = std::stoul(about.substr(1));
    if (n < g_world.widgets.size()) out->push_back(g_world.widgets[n].get());
  }
  if (!asked_at_all) replay::answer_of<bool>("views.window", "", std::string(id));   // written down as not recorded
  return out;
}

std::optional<Widget> window(std::string_view id) {
  const std::optional<std::vector<Widget>> w = windows(id);
  if (!w) return std::nullopt;
  return w->empty() ? nullptr : w->front();
}

std::vector<std::string_view> ingame_classes() { return {}; }   // the snapshots know only the windows they name
std::optional<bool> character_traits_expanded() {
  return replay::answer_of<std::optional<bool>>("views.traits_expanded", "", "");
}
}  // namespace views

namespace hud {
// A snapshot from before the engine was asked has no answer: in_game() then reads the widgets, as it did then.
std::optional<bool> session_in_game() { return replay::answer_of<std::optional<bool>>("hud.in_game", "", ""); }
int speed() { return replay::answer_of<int>("hud.speed", "", ""); }
std::optional<bool> manually_paused() { return replay::answer_of<std::optional<bool>>("hud.manually_paused", "", ""); }
std::optional<bool> paused_by_event() { return replay::answer_of<std::optional<bool>>("hud.paused_by_event", "", ""); }
}  // namespace hud

namespace character_list {
bool available() { return replay::answer_of<bool>("lists.available", "", ""); }
std::vector<Entry> entries(Widget grid) {
  return replay::answer_of<std::vector<Entry>>("lists.entries", replay::about_widget(grid), "");
}
bool is_character_grid(Widget grid) {
  return replay::answer_of<bool>("lists.is_character_grid", replay::about_widget(grid), "");
}
const void* character(std::uint32_t id) {
  if (!replay::answer_of<bool>("lists.character", "", std::to_string(id))) return nullptr;
  auto& token = g_world.characters[id];
  if (!token) token = std::make_unique<std::uint32_t>(id);
  return token.get();
}
std::optional<int> opinion(Widget grid, std::uint32_t id) {
  return replay::answer_of<std::optional<int>>("lists.opinion", replay::about_widget(grid), std::to_string(id));
}
std::vector<std::string> sort_keys(Widget grid) {
  return replay::answer_of<std::vector<std::string>>("lists.sort_keys", replay::about_widget(grid), "");
}
std::vector<std::string> traits(Widget grid, std::uint32_t id) {
  return replay::answer_of<std::vector<std::string>>("lists.traits", replay::about_widget(grid), std::to_string(id));
}
}  // namespace character_list

namespace text {
bool available() { return replay::answer_of<bool>("text.available", "", ""); }
std::string evaluate(std::string_view expression) { return evaluate_for(nullptr, expression); }
std::string evaluate_for(const void* character, std::string_view expression, const char* scope) {
  std::string about;
  if (character)
    for (const auto& [id, token] : g_world.characters)
      if (token.get() == character) about = "c" + std::to_string(id);
  return replay::text_answer("text.evaluate_for", about, std::string(scope ? scope : "") + "|" + std::string(expression));
}
Locked::Locked() { slot_ = 0; }   // nothing to lock: the replay has one thread
Locked::~Locked() { slot_ = -1; }
bool begun() { return false; }
void ended() {}
std::string recover() { return {}; }
std::string evaluate_in(void* widget, std::string_view expression) {
  return replay::text_answer("text.evaluate_in", replay::about_widget(widget), std::string(expression));
}
}  // namespace text

namespace rules {
bool init(const Services*, std::string*) { return true; }
bool ready() { return replay::answer_of<bool>("rules.ready", "", ""); }
std::vector<Rule> visible() { return replay::answer_of<std::vector<Rule>>("rules.visible", "", ""); }
std::vector<Option> options(const std::string& key) { return replay::answer_of<std::vector<Option>>("rules.options", "", key); }
void choose(const std::string& key, int index) { replay::call("rules.choose " + key + " " + std::to_string(index)); }
}  // namespace rules

namespace toasts {
int count() { return replay::answer_of<int>("toasts.count", "", ""); }
void hold() { replay::call("toasts.hold"); }
void release() { replay::call("toasts.release"); }
void dismiss() { replay::call("toasts.dismiss"); }
}  // namespace toasts

namespace memories {
std::optional<bool> newest_first() { return replay::answer_of<std::optional<bool>>("memories.newest_first", "", ""); }
}  // namespace memories

namespace frontend {
bool init(const Services*) { return true; }
std::optional<bool> saves_listed() { return replay::answer_of<std::optional<bool>>("frontend.saves_listed", "", ""); }
}  // namespace frontend

namespace map {
bool available() { return replay::answer_of<bool>("map.available", "", ""); }
core::map::ProvinceFacts Source::province(int id) {
  return replay::answer_of<core::map::ProvinceFacts>("map.province", "", std::to_string(id));
}
core::map::TitleFacts Source::title(uint32_t id) {
  return replay::answer_of<core::map::TitleFacts>("map.title", "", std::to_string(id));
}
std::pair<int, int> Source::title_centre(uint32_t id) {
  return replay::answer_of<std::pair<int, int>>("map.title_centre", "", std::to_string(id));
}
uint32_t Source::region_count() { return replay::answer_of<std::uint32_t>("map.region_count", "", "", 0); }
std::string Source::region_key(uint32_t i) { return replay::answer_of<std::string>("map.region_key", "", std::to_string(i)); }
core::map::RegionFacts Source::region(uint32_t i) {
  return replay::answer_of<core::map::RegionFacts>("map.region", "", std::to_string(i));
}
core::map::Speeds speeds() { return replay::answer_of<core::map::Speeds>("map.speeds", "", ""); }
uint32_t capital_barony() {
  return replay::answer_of<std::uint32_t>("map.capital_barony", "", "", core::map::kNoTitle);
}
Place place_of_province(int id) {
  Source source;
  const core::map::ProvinceFacts f = source.province(id);
  return f.barony != core::map::kNoTitle ? Place::title(f.barony) : Place::province(static_cast<uint32_t>(id));
}
std::string name(const Place& p) { return replay::text_answer("map.name", "", p.key()); }
std::string tooltip(const Place& p) { return replay::text_answer("map.tooltip", "", p.key()); }
std::string county_culture(int province) {
  return replay::text_answer("map.county_culture", "", std::to_string(province));
}
std::string county_rite(int province) { return replay::text_answer("map.county_rite", "", std::to_string(province)); }
std::string terrain(int province) { return replay::text_answer("map.terrain", "", std::to_string(province)); }
std::pair<int, int> garrison(int province) {
  return replay::answer_of<std::pair<int, int>>("map.garrison", "", std::to_string(province), {-1, -1});
}
std::vector<uint32_t> selected_units() { return replay::answer_of<std::vector<uint32_t>>("map.selected_units", "", ""); }
core::map::Speeds unit_speeds(uint32_t unit) {
  return replay::answer_of<core::map::Speeds>("map.unit_speeds", "", std::to_string(unit));
}
int unit_province(uint32_t unit) { return replay::answer_of<int>("map.unit_province", "", std::to_string(unit)); }
std::string movement_readout(int province) { return replay::text_answer("map.movement_readout", "", std::to_string(province)); }
int order_move(int province, bool append, bool gather) {
  replay::call("map.order_move " + std::to_string(province) + (append ? " append" : "") + (gather ? "" : " no-gather"));
  return 1;
}
void show(const Place& p, Source&) { replay::call("map.show " + p.key()); }
TitlePick title_pick() { return static_cast<TitlePick>(replay::answer_of<int>("map.title_pick", "", "")); }
std::string title_pick_tooltip(int province) {
  return replay::text_answer("map.title_pick_tooltip", "", std::to_string(province));
}
std::vector<uint32_t> title_pick_titles() { return replay::answer_of<std::vector<uint32_t>>("map.title_pick_titles", "", ""); }
void title_pick_select(uint32_t title) { replay::call("map.title_pick_select " + std::to_string(title)); }
bool activity_pick() { return replay::answer_of<bool>("map.activity_pick", "", ""); }
std::string activity_pick_tooltip(int province) {
  return replay::text_answer("map.activity_pick_tooltip", "", std::to_string(province));
}
std::vector<uint32_t> activity_pick_offered() { return replay::answer_of<std::vector<uint32_t>>("map.activity_pick_offered", "", ""); }
bool activity_pick_select(int province) {
  replay::call("map.activity_pick_select " + std::to_string(province));
  return true;
}
}  // namespace map

namespace audio {
void play(const char* event) { replay::call(std::string("sound ") + (event ? event : "")); }
}  // namespace audio

}  // namespace ck3::game
