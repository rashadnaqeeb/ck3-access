#include "app/mod_settings.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>

#include "app/app.h"
#include "app/speech.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "core/overlay_screens.h"
#include "core/settings.h"
#include "game/keys.h"
#include "platform.h"

namespace ck3::app::mod_settings {
namespace {

namespace mf = core::map_fields;
namespace st = core::settings;

constexpr std::string_view kEarlier = "settings.earlier";   // Shift+Up: the focused item one place earlier
constexpr std::string_view kLater = "settings.later";       // Shift+Down

// ---- the settings and their file ----

// Every setting, declared once. The file's names are the paths ("ui.role", "map.army"): keep the keys.
struct Tree {
  st::Store store;
  st::Bool* role = nullptr;
  st::Bool* position = nullptr;
  std::vector<mf::LayoutSetting*> layouts;   // in mf::contexts() order
  bool persist = false;                      // a file to write (not in the replay)
  std::string path;

  Tree() {
    st::Category& map = store.root().add<st::Category>("map", "settings.tab.map");
    for (std::string_view c : mf::contexts())
      layouts.push_back(&map.add<mf::LayoutSetting>(std::string(c), "map_context." + std::string(c)));
    st::Category& ui = store.root().add<st::Category>("ui", "settings.tab.ui");
    role = &ui.add<st::Bool>("role", "settings.ui.role", true);
    position = &ui.add<st::Bool>("position", "settings.ui.position", true);
  }
};

std::unique_ptr<Tree> g_tree;

void write_file() {
  if (!g_tree || !g_tree->persist) return;
  const std::string& p = g_tree->path;
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(p).parent_path(), ec);
  const std::string tmp = p + ".new";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) {
      log_line("settings: " + tmp + " could not be written");
      return;
    }
    out << g_tree->store.save_text();
  }
  std::filesystem::rename(tmp, p, ec);
  if (ec) log_line("settings: " + p + " could not be replaced: " + ec.message());
}

// A file that could not be used is moved aside, never written over: the player's settings stay to be looked at.
void set_aside(const std::string& p, const std::string& as, const std::string& why) {
  const std::string aside = (std::filesystem::path(p).parent_path() / as).string();
  std::error_code ec;
  std::filesystem::remove(aside, ec);
  std::filesystem::rename(p, aside, ec);
  log_line("settings: " + p + " " + why + "; it is kept as " + aside + " and the defaults are used");
}

Tree& tree() {
  if (g_tree) return *g_tree;
  g_tree = std::make_unique<Tree>();
  g_tree->store.on_save = write_file;
  const std::string dir = platform::user_folder();
  // No install folder: the replay, which must not touch the player's file.
  g_tree->persist = !folder().empty() && !dir.empty();
  if (!g_tree->persist) return *g_tree;
  g_tree->path = dir + "/settings.json";
  std::ifstream in(g_tree->path, std::ios::binary);
  if (!in) return *g_tree;   // none yet: the defaults, and a file at the first change
  std::stringstream text;
  text << in.rdbuf();
  in.close();
  std::string error;
  switch (g_tree->store.load(text.str(), &error)) {
    case st::Store::Loaded::Applied: break;
    case st::Store::Loaded::Unreadable: set_aside(g_tree->path, "settings.bad.json", "could not be read (" + error + ")"); break;
    case st::Store::Loaded::OtherVersion: set_aside(g_tree->path, "settings.old.json", "is of another version (" + error + ")"); break;
  }
  return *g_tree;
}

mf::LayoutSetting* layout_of(std::string_view context) {
  for (mf::LayoutSetting* l : tree().layouts)
    if (l->context() == context) return l;
  return nullptr;
}

std::string field_name(mf::Field f) { return loc::text("map_field." + std::string(mf::id(f))); }

// ---- the screen ----

// The tabs, alphabetical by their English names, after wotr-access's: each the category of the tree it shows.
constexpr std::string_view kTabs[] = {"map", "ui"};

bool g_open = false;
std::size_t g_tab = 0;
std::string g_context;   // opened on this map's items, until the first build lands there

core::ControlId id_of(const std::string& what) { return core::ControlId::structural(core::Key("set:" + what)); }

class SettingsScreen : public core::Screen {
 public:
  std::string_view key() const override { return "mod_settings"; }
  std::string screen_name() const override { return loc::text("settings.title"); }
  bool is_active() override { return g_open; }
  // Over every window of the game's, and every screen of the mod's (wotr-access: layer 39, the top).
  int layer() const override { return 1000000; }
  bool wrap() const override { return true; }
  core::Key initial_focus_stop() const override { return core::Key(g_context.empty() ? "tabs" : "content"); }
  std::vector<core::InputCategory> input_categories() const override {
    return {core::InputCategory::UI, core::InputCategory::Settings};
  }
  void on_pop() override { g_context.clear(); }
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [] { close(); }},
            {std::string(kOpen), [] { close(); }},
            {std::string(kEarlier), [] { move(-1); }},
            {std::string(kLater), [] { move(1); }}};
  }

  void build(core::GraphBuilder& b) override {
    b.begin_stop("tabs").push_context(loc::text("settings.categories"));
    for (std::size_t i = 0; i < std::size(kTabs); ++i)
      b.add_item(id_of("tab:" + std::string(kTabs[i])),
                 core::controls::tab([i] { return tab_name(i); }, [i] { return g_tab == i; }, [i] { g_tab = i; }));
    b.pop_context();
    // Content keys carry the tab, so switching tabs keys the content anew and each tab keeps its own place.
    b.begin_stop("content");
    st::Category* cat = tree().store.root().get<st::Category>(kTabs[g_tab]);
    if (cat) emit_category(b, *cat);
    if (!g_context.empty() && kTabs[g_tab] == "map") {
      if (mf::LayoutSetting* l = layout_of(g_context))
        b.set_start(item_id(*l, l->get().front().field));
      g_context.clear();
    }
    b.begin_stop("reset_tab").add_item(
        id_of("reset_tab"), core::controls::button([] { return loc::text("settings.reset_tab", {{"name", tab_name(g_tab)}}); },
                                                   [] { reset_tab(); }));
    b.begin_stop("reset_all").add_item(
        id_of("reset_all"), core::controls::button([] { return loc::text("settings.reset_all"); }, [] { reset_all(); }));
  }

 private:
  static std::string tab_name(std::size_t i) { return loc::text("settings.tab." + std::string(kTabs[i])); }

  static core::ControlId item_id(const mf::LayoutSetting& l, mf::Field f) {
    return id_of(l.full_path() + ":" + std::string(mf::id(f)));
  }

  // A category's settings, each as the control its type is (wotr-access's ModSettingNodes.Emit): a layout as its
  // context's items under its name, a flat group (a region: Ctrl+Up and Ctrl+Down jump between them).
  void emit_category(core::GraphBuilder& b, st::Category& cat) {
    for (const auto& child : cat.children()) {
      st::Setting* s = child.get();
      if (s->hidden) continue;
      if (auto* l = dynamic_cast<mf::LayoutSetting*>(s)) emit_layout(b, *l);
      else if (auto* c = dynamic_cast<st::Category*>(s)) emit_category(b, *c);
      else if (auto* v = dynamic_cast<st::Bool*>(s))
        b.add_item(id_of(v->full_path()),
                   core::controls::toggle([v] { return v->label(); }, [v] { return v->get(); }, [v] { v->set(!v->get()); }));
      else if (auto* n = dynamic_cast<st::Int*>(s))
        b.add_item(id_of(n->full_path()),
                   core::controls::slider([n] { return n->label(); }, [n] { return std::to_string(n->get()); },
                                          [n](int sign, bool) { n->set(n->get() + sign * n->step()); }));
      else if (auto* ch = dynamic_cast<st::Choice*>(s))
        b.add_item(id_of(ch->full_path()),
                   core::controls::dropdown([ch] { return ch->label(); },
                                            [ch] { return ch->index() >= 0 ? loc::text(ch->options()[ch->index()].label_key) : std::string(); },
                                            [this, ch] { open_choice(*ch); }));
    }
  }

  void emit_layout(core::GraphBuilder& b, mf::LayoutSetting& l) {
    b.set_region(core::Key("set:" + l.full_path())).push_context(l.label());
    for (const mf::Entry& e : l.get()) {
      const mf::Field f = e.field;
      mf::LayoutSetting* lp = &l;
      b.add_item(item_id(l, f), core::controls::toggle(
                                    [f] { return field_name(f); },
                                    [lp, f] {
                                      for (const mf::Entry& x : lp->get())
                                        if (x.field == f) return x.on;
                                      return false;
                                    },
                                    [lp, f] {
                                      mf::Layout changed = lp->get();
                                      for (mf::Entry& x : changed)
                                        if (x.field == f) x.on = !x.on;
                                      lp->set(std::move(changed));
                                    }));
    }
    b.pop_context();
    b.set_region({});
  }

  void open_choice(st::Choice& c) {
    std::vector<std::string> labels;
    for (const st::Choice::Option& o : c.options()) labels.push_back(loc::text(o.label_key));
    st::Choice* cp = &c;
    core::ChoiceScreen::open(*this, c.label(), labels, c.index(), [cp](int i) {
      if (i >= 0 && static_cast<std::size_t>(i) < cp->options().size()) cp->set(cp->options()[static_cast<std::size_t>(i)].id);
    });
  }

  // Shift+Up and Shift+Down on a layout's item: it moves within its map; focus stays on it, so the new place is said.
  static void move(int by) {
    const std::optional<core::ControlId> row = focused_row();
    if (!row || kTabs[g_tab] != "map") return;
    for (mf::LayoutSetting* l : tree().layouts) {
      mf::Layout changed = l->get();
      for (std::size_t i = 0; i < changed.size(); ++i) {
        if (item_id(*l, changed[i].field) != *row) continue;
        std::size_t at = i;
        if (mf::move(changed, i, by)) {
          l->set(changed);
          at = by < 0 ? i - 1 : i + 1;
        }
        speech::speak(loc::text("nav.position", {{"index", std::to_string(at + 1)}, {"count", std::to_string(changed.size())}}),
                      true);
        return;
      }
    }
  }

  static void reset_tab() {
    st::Store& store = tree().store;
    if (st::Category* cat = store.root().get<st::Category>(kTabs[g_tab])) store.batch([cat] { cat->reset_to_default(); });
    speech::speak(loc::text("settings.reset_tab_done", {{"name", tab_name(g_tab)}}), true);
  }

  static void reset_all() {
    st::Store& store = tree().store;
    store.batch([&store] { store.root().reset_to_default(); });
    speech::speak(loc::text("settings.reset_all_done"), true);
  }
};

}  // namespace

const mf::Layout& map_layout(std::string_view context) {
  static const mf::Layout kNone;
  const mf::LayoutSetting* l = layout_of(context);
  return l ? l->get() : (l = layout_of("map")) ? l->get() : kNone;
}

bool announces(std::string_view part) {
  Tree& t = tree();
  if (part == "role") return t.role->get();
  if (part == "position") return t.position->get();
  return true;
}

void open() {
  g_open = true;
  g_tab = 0;
  g_context.clear();
}

void open_map(std::string_view context) {
  g_open = true;
  for (std::size_t i = 0; i < std::size(kTabs); ++i)
    if (kTabs[i] == "map") g_tab = i;
  g_context = std::string(context);
}

void close() { g_open = false; }

void register_screen(core::ScreenManager& screens) { screens.register_screen(std::make_unique<SettingsScreen>()); }

void register_keys(core::InputManager& m) {
  // F12 is the game's screenshot key; the mod takes it (the user, 2026-11-22)
  m.register_action(std::string(kOpen), {}, core::InputCategory::Global, [] {
     if (act_on_current(kOpen)) return;
     g_open ? close() : open();
   }).bind(game::keys::F1 + 11);
  // only while the settings have focus (InputCategory::Settings): elsewhere Shift+Up and Shift+Down are free
  m.register_action(std::string(kEarlier), {}, core::InputCategory::Settings, [] { act_on_current(kEarlier); })
      .bind(game::keys::Up, false, true);
  m.register_action(std::string(kLater), {}, core::InputCategory::Settings, [] { act_on_current(kLater); })
      .bind(game::keys::Down, false, true);
}

void reset() {
  g_tree.reset();
  g_open = false;
  g_tab = 0;
  g_context.clear();
}

std::string state() {
  if (!g_open) return {};
  return std::string(kTabs[g_tab]) + (g_context.empty() ? "" : ":" + g_context);
}

std::string file_text() { return tree().store.save_text(); }

void restore(const std::string& s, const std::string& text) {
  Tree& t = tree();
  if (!text.empty()) t.store.load(text);
  if (s.empty()) return;
  const std::string tab = s.substr(0, s.find(':'));
  g_open = true;
  for (std::size_t i = 0; i < std::size(kTabs); ++i)
    if (kTabs[i] == tab) g_tab = i;
  g_context = s.find(':') == std::string::npos ? std::string() : s.substr(s.find(':') + 1);
}

}  // namespace ck3::app::mod_settings
