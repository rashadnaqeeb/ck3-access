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

// A list over another screen: Escape or F12 closes it, back where the player was.
class Page : public core::Screen {
 public:
  bool is_active() override { return false; }
  bool wrap() const override { return true; }
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [this] { close(); }}, {std::string(kOpen), [this] { close(); }}};
  }

 protected:
  void close() {
    if (core::Screen* p = parent()) p->remove_child();
  }
};

// One map context's items, in the order a row says them: Enter turns one on or off, Shift+Up and Shift+Down move it.
class MapPage : public Page {
 public:
  explicit MapPage(std::string context) : context_(std::move(context)) {}
  std::string_view key() const override { return "mod_settings.map"; }
  std::string screen_name() const override {
    return loc::text("settings.map", {{"context", context_name(context_)}});
  }
  std::vector<core::ScreenAction> actions() override {
    std::vector<core::ScreenAction> out = Page::actions();
    out.push_back({std::string(kEarlier), [this] { move(-1); }});
    out.push_back({std::string(kLater), [this] { move(1); }});
    return out;
  }
  void build(core::GraphBuilder& b) override {
    const mf::Layout layout = map_layout(context_);
    for (const mf::Entry& e : layout) {
      const mf::Field f = e.field;
      auto vt = core::controls::toggle([f] { return field_name(f); },
                                       [this, f] {
                                         for (const mf::Entry& x : map_layout(context_))
                                           if (x.field == f) return x.on;
                                         return false;
                                       },
                                       [this, f] {
                                         mf::Layout l = map_layout(context_);
                                         for (mf::Entry& x : l)
                                           if (x.field == f) x.on = !x.on;
                                         set_map_layout(context_, l);
                                       });
      b.add_item(id_of(f), vt);
    }
  }

 private:
  static core::ControlId id_of(mf::Field f) {
    return core::ControlId::structural(core::Key("field:" + std::string(mf::id(f))));
  }
  void move(int by) {
    const std::optional<core::ControlId> row = focused_row();
    if (!row) return;
    mf::Layout l = map_layout(context_);
    for (std::size_t i = 0; i < l.size(); ++i) {
      if (id_of(l[i].field) != *row) continue;
      std::size_t at = i;
      if (mf::move(l, i, by)) {
        set_map_layout(context_, l);
        at = by < 0 ? i - 1 : i + 1;
      }
      // where it is now (at an end, where it stays): focus does not move, so nothing else says it
      speech::speak(loc::text("nav.position", {{"index", std::to_string(at + 1)}, {"count", std::to_string(l.size())}}),
                    true);
      return;
    }
  }
  std::string context_;
};

// Everything the mod lets the player set: for now, each map context's layout.
class ListPage : public Page {
 public:
  std::string_view key() const override { return "mod_settings"; }
  std::string screen_name() const override { return loc::text("settings.title"); }
  void build(core::GraphBuilder& b) override {
    for (std::string_view c : mf::contexts()) {
      const std::string context(c);
      b.add_item(core::ControlId::structural(core::Key("map:" + context)),
                 core::controls::button([context] { return loc::text("settings.map", {{"context", context_name(context)}}); },
                                        [this, context] { open_map(*this, context); }));
    }
  }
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

void open(core::Screen& from) { from.deepest()->push_child(std::make_unique<ListPage>()); }

void open_map(core::Screen& from, std::string_view context) {
  from.deepest()->push_child(std::make_unique<MapPage>(std::string(context)));
}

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
