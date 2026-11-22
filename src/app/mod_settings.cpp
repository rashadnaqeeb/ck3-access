#include "app/mod_settings.h"

#include <cstdio>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>

#include "app/app.h"
#include "app/speech.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/json.h"
#include "core/loc.h"
#include "game/keys.h"

namespace ck3::app::mod_settings {
namespace {

namespace mf = core::map_fields;

constexpr std::string_view kEarlier = "settings.earlier";   // Shift+Up: the focused item one place earlier
constexpr std::string_view kLater = "settings.later";       // Shift+Down

// The file as last read or written; read on first use (a new core reads it again).
std::optional<core::Json> g_file;

std::string path() {
  const std::string dir = folder();
  return dir.empty() ? std::string() : dir + "/settings.json";
}

core::Json& file() {
  if (g_file) return *g_file;
  g_file = core::Json::make_object();
  const std::string p = path();
  if (p.empty()) return *g_file;
  std::ifstream in(p, std::ios::binary);
  if (!in) return *g_file;
  std::stringstream text;
  text << in.rdbuf();
  core::Json read;
  std::string error;
  if (core::parse_json(core::strip_bom(text.str()), read, error) && read.type == core::Json::Type::Object)
    g_file = std::move(read);
  else
    log_line("settings: " + p + " could not be read (" + error + "); the defaults are used");
  return *g_file;
}

void save() {
  const std::string p = path();
  if (p.empty() || !g_file) return;
  const std::string tmp = p + ".new";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) {
      log_line("settings: " + tmp + " could not be written");
      return;
    }
    out << core::write_json(*g_file);
  }
  if (std::rename(tmp.c_str(), p.c_str()) != 0) log_line("settings: " + p + " could not be replaced");
}

std::string context_name(std::string_view context) { return loc::text("map_context." + std::string(context)); }
std::string field_name(mf::Field f) { return loc::text("map_field." + std::string(mf::id(f))); }

bool flag(std::string_view group, std::string_view name, bool fallback) {
  const core::Json* g = file().get(group);
  const core::Json* v = g ? g->get(name) : nullptr;
  return v && v->type == core::Json::Type::Bool ? v->boolean : fallback;
}

void set_flag(std::string_view group, std::string_view name, bool value) {
  core::Json& f = file();
  core::Json g = f.get(group) && f.get(group)->type == core::Json::Type::Object ? *f.get(group) : core::Json::make_object();
  core::Json v;
  v.type = core::Json::Type::Bool;
  v.boolean = value;
  g.set(std::string(name), std::move(v));
  f.set(std::string(group), std::move(g));
  save();
}

void forget(std::string_view group) {
  core::Json& f = file();
  core::Json out = core::Json::make_object();
  for (auto& [k, v] : f.object)
    if (k != group) out.object.emplace_back(k, v);
  f = std::move(out);
  save();
}

// The tabs, after wotr-access's ModSettingsScreen: the categories as the first stop, the selected one's settings,
// then Reset this tab and Reset all. Alphabetical by their English names.
constexpr std::string_view kTabs[] = {"map", "ui"};

core::ControlId field_id(std::string_view context, mf::Field f) {
  return core::ControlId::structural(core::Key("set:map:" + std::string(context) + ":" + std::string(mf::id(f))));
}

class SettingsScreen : public core::Screen {
 public:
  // `context`: opened from a map, on the Map tab at that map's items; empty for the first tab.
  explicit SettingsScreen(std::string context) : context_(std::move(context)) {
    if (!context_.empty()) start_ = field_id(context_, map_layout(context_).front().field);
  }
  std::string_view key() const override { return "mod_settings"; }
  std::string screen_name() const override { return loc::text("settings.title"); }
  bool is_active() override { return false; }
  core::Key initial_focus_stop() const override { return core::Key(context_.empty() ? "tabs" : "content"); }
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [this] { close(); }},
            {std::string(kOpen), [this] { close(); }},
            {std::string(kEarlier), [this] { move(-1); }},
            {std::string(kLater), [this] { move(1); }}};
  }

  void build(core::GraphBuilder& b) override {
    b.begin_stop("tabs");
    for (std::size_t i = 0; i < std::size(kTabs); ++i)
      b.add_item(core::ControlId::structural(core::Key("set:tab:" + std::string(kTabs[i]))),
                 core::controls::tab([i] { return tab_name(i); }, [this, i] { return tab_ == i; }, [this, i] { tab_ = i; }));
    b.begin_stop("content");
    if (kTabs[tab_] == "map") build_map(b);
    else build_ui(b);
    if (start_) {
      b.set_start(*start_);
      start_.reset();
    }
    b.begin_stop("reset_tab").add_item(
        core::ControlId::structural(core::Key("set:reset_tab")),
        core::controls::button([this] { return loc::text("settings.reset_tab", {{"name", tab_name(tab_)}}); },
                               [this] {
                                 forget(kTabs[tab_]);
                                 speech::speak(loc::text("settings.reset_done"), true);
                               }));
    b.begin_stop("reset_all").add_item(core::ControlId::structural(core::Key("set:reset_all")),
                                       core::controls::button([] { return loc::text("settings.reset_all"); }, [] {
                                         file() = core::Json::make_object();
                                         save();
                                         speech::speak(loc::text("settings.reset_done"), true);
                                       }));
  }

 private:
  static std::string tab_name(std::size_t i) { return loc::text("settings.tab." + std::string(kTabs[i])); }

  // Each map's items, under its name: Enter turns one on or off, Shift+Up and Shift+Down move it within its map.
  void build_map(core::GraphBuilder& b) {
    for (std::string_view c : mf::contexts()) {
      const std::string context(c);
      b.set_region(core::Key("set:map:" + context)).push_context(context_name(context));
      for (const mf::Entry& e : map_layout(context)) {
        const mf::Field f = e.field;
        b.add_item(field_id(context, f),
                   core::controls::toggle(
                       [f] { return field_name(f); },
                       [context, f] {
                         for (const mf::Entry& x : map_layout(context))
                           if (x.field == f) return x.on;
                         return false;
                       },
                       [context, f] {
                         mf::Layout l = map_layout(context);
                         for (mf::Entry& x : l)
                           if (x.field == f) x.on = !x.on;
                         set_map_layout(context, l);
                       }));
      }
      b.pop_context();
    }
    b.set_region({});
  }

  // What every control says besides its name: its role ("button") and its place in the list ("2 of 6").
  void build_ui(core::GraphBuilder& b) {
    for (const char* name : {"role", "position"}) {
      const std::string n = name;
      b.add_item(core::ControlId::structural(core::Key("set:ui:" + n)),
                 core::controls::toggle([n] { return loc::text("settings.ui." + n); }, [n] { return flag("ui", n, true); },
                                        [n] { set_flag("ui", n, !flag("ui", n, true)); }));
    }
  }

  void move(int by) {
    const std::optional<core::ControlId> row = focused_row();
    if (!row || kTabs[tab_] != "map") return;
    for (std::string_view c : mf::contexts()) {
      mf::Layout l = map_layout(c);
      for (std::size_t i = 0; i < l.size(); ++i) {
        if (field_id(c, l[i].field) != *row) continue;
        std::size_t at = i;
        if (mf::move(l, i, by)) {
          set_map_layout(c, l);
          at = by < 0 ? i - 1 : i + 1;
        }
        // where it is now (at an end, where it stays): focus does not move, so nothing else says it
        speech::speak(
            loc::text("nav.position", {{"index", std::to_string(at + 1)}, {"count", std::to_string(l.size())}}), true);
        return;
      }
    }
  }

  void close() {
    if (core::Screen* p = parent()) p->remove_child();
  }

  std::string context_;
  std::optional<core::ControlId> start_;
  std::size_t tab_ = 0;
};

}  // namespace

mf::Layout map_layout(std::string_view context) {
  const core::Json* map = file().get("map");
  const core::Json* stored = map ? map->get(context) : nullptr;
  return stored ? mf::from_json(*stored, context) : mf::defaults(context);
}

void set_map_layout(std::string_view context, const mf::Layout& layout) {
  core::Json& f = file();
  core::Json map = f.get("map") && f.get("map")->type == core::Json::Type::Object ? *f.get("map") : core::Json::make_object();
  map.set(std::string(context), mf::to_json(layout));
  f.set("map", std::move(map));
  save();
}

void open(core::Screen& from) { from.deepest()->push_child(std::make_unique<SettingsScreen>(std::string())); }

void open_map(core::Screen& from, std::string_view context) {
  from.deepest()->push_child(std::make_unique<SettingsScreen>(std::string(context)));
}

bool announces(std::string_view part) { return flag("ui", part, true); }

void register_keys(core::InputManager& m) {
  // F12 is the game's screenshot key; the mod takes it (the user, 2026-11-22)
  m.register_action(std::string(kOpen), {}, core::InputCategory::Global, [] {
     if (act_on_current(kOpen)) return;
     if (core::Screen* s = current_screen()) open(*s);
   }).bind(game::keys::F1 + 11);
  m.register_action(std::string(kEarlier), {}, core::InputCategory::UI, [] { act_on_current(kEarlier); })
      .bind(game::keys::Up, false, true);
  m.register_action(std::string(kLater), {}, core::InputCategory::UI, [] { act_on_current(kLater); })
      .bind(game::keys::Down, false, true);
}

void reset() { g_file.reset(); }

}  // namespace ck3::app::mod_settings
