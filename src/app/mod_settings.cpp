#include "app/mod_settings.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>

#include "app/app.h"
#include "app/speech.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "core/message_builder.h"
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

core::InputManager* g_input = nullptr;   // the actions whose keys the Input tab sets (init)

// The Input tab's sections (wotr-access's display categories) and, within the general one, its groups: by the
// action's id. On the screen only: an action's setting is "input.<its id>" in the file.
struct Section { const char* key; std::vector<core::InputCategory> categories; };
const Section kSections[] = {
    {"general", {core::InputCategory::Global, core::InputCategory::InGame, core::InputCategory::Windows}},
    {"menus", {core::InputCategory::UI, core::InputCategory::Settings}},
    {"map", {core::InputCategory::Map}},
};
std::string group_of(const std::string& id) {
  static const std::pair<const char*, const char*> kGroups[] = {
      {"screen.", "screens"}, {"time.", "time"}, {"window.", "windows"}, {"event.", "events"}, {"settings.", "settings"}};
  for (const auto& [prefix, group] : kGroups)
    if (id.rfind(prefix, 0) == 0) return group;
  return {};
}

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
    if (g_input) add_input(store.root().add<st::Category>("input", "settings.tab.input"));
  }

  // Every action, as wotr-access lays them out: a section per kind of key, in it the groups first, then the rest,
  // each alphabetical by its name in the player's language.
  static void add_input(st::Category& input) {
    auto by_label = [](const core::InputAction* a, const core::InputAction* b) { return a->label().resolve() < b->label().resolve(); };
    for (const Section& sec : kSections) {
      st::Category& section = input.add<st::Category>(sec.key, "input." + std::string(sec.key), false);
      std::map<std::string, std::vector<core::InputAction*>> groups;
      std::vector<core::InputAction*> rest;
      for (const auto& a : g_input->actions()) {
        if (std::find(sec.categories.begin(), sec.categories.end(), a->category()) == sec.categories.end()) continue;
        const std::string g = group_of(a->key());
        (g.empty() ? rest : groups[g]).push_back(a.get());
      }
      std::vector<std::string> names;
      for (const auto& [g, list] : groups) names.push_back(g);
      std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
        return loc::text("input.group." + a) < loc::text("input.group." + b);
      });
      for (const std::string& g : names) {
        st::Category& group = section.add<st::Category>(g, "input.group." + g, false);
        std::vector<core::InputAction*>& list = groups[g];
        std::sort(list.begin(), list.end(), by_label);
        for (core::InputAction* a : list) group.add<st::Binding>(*a);
      }
      std::sort(rest.begin(), rest.end(), by_label);
      for (core::InputAction* a : rest) section.add<st::Binding>(*a);
    }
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

// ---- the keys ----

std::string chord_text(const core::Chord& c) { return c.display([](int code) { return game::keys::spoken_name(code); }); }

// An action's keys as said: "Shift+Space, Ctrl+P", or "not bound".
std::string keys_text(const core::InputAction& a) {
  core::MessageBuilder m;
  for (const core::Chord& c : a.bindings()) m.list_item().fragment(chord_text(c));
  return m.empty() ? loc::text("value.not_bound") : m.build();
}

// Taking a new key for an action (wotr-access's ModKeyCaptureScreen), as a child of the settings: no other key does
// anything meanwhile (captures_all_keys), and the game has none. It waits for the key that opened it to be let go,
// takes the next key with the modifiers held, and stays until that key is let go too, so it goes nowhere else.
// Escape cancels. A key the same kind of action has (the same input category) is taken from it, and said; another
// category's is allowed, as the screen in front decides which of them a key means. Adding a key the action has
// already is refused.
class KeyCapture : public core::Screen {
 public:
  KeyCapture(core::InputAction& action, bool append) : action_(action), append_(append) {}
  std::string_view key() const override { return "mod_settings.capture"; }
  bool is_active() override { return false; }   // only ever a child screen
  bool captures_raw_input() const override { return true; }
  bool captures_all_keys() const override { return true; }
  void on_focus() override {
    speech::speak(loc::text("rebind.prompt", {{"action", action_.label().resolve()}}), true);
  }
  void on_update() override {
    const core::KeySource& keys = game::keys::source();
    if (release_ >= 0) {
      if (!keys.held(release_)) close();
      return;
    }
    if (!armed_) {   // the Enter that opened it, still down
      armed_ = !any_held(keys);
      return;
    }
    for (int code = 0; code < 256; ++code) {
      if (!keys.just_pressed(code) || is_modifier(code)) continue;
      if (code == game::keys::Escape) {
        speech::speak(loc::text("rebind.cancelled"), true);
        release_ = code;
        return;
      }
      if (keys.other()) continue;   // Command on the Mac with a key that is not an arrow: no chord
      const core::Chord chord{code, keys.ctrl(), keys.shift(), keys.alt()};
      if (game::keys::spoken_name(code).empty()) {
        speech::speak(loc::text("rebind.unnamed"), true);
        return;
      }
      if (take(chord)) release_ = code;
      return;
    }
  }

 private:
  static bool is_modifier(int code) { return code >= game::keys::LeftCtrl && code <= game::keys::RightGui; }
  static bool any_held(const core::KeySource& keys) {
    for (int code = 0; code < 256; ++code)
      if (!is_modifier(code) && keys.held(code)) return true;
    return false;
  }
  // Whether the key was taken (an added key the action has already is not: another is waited for).
  bool take(const core::Chord& chord) {
    const auto& mine = action_.bindings();
    if (append_ && std::find(mine.begin(), mine.end(), chord) != mine.end()) {
      speech::speak(loc::text("rebind.conflict", {{"combo", chord_text(chord)}, {"other", action_.label().resolve()}}), true);
      return false;
    }
    std::string said;
    if (g_input)
      for (const auto& other : g_input->actions()) {
        if (other.get() == &action_ || other->category() != action_.category()) continue;
        if (other->remove_binding(chord))
          said = loc::text("rebind.stolen", {{"combo", chord_text(chord)}, {"other", other->label().resolve()}});
      }
    if (!append_) action_.clear_bindings();
    action_.bind(chord);
    // the row, read again as focus comes back to it, says the new keys: only a key taken from another is news
    if (!said.empty()) speech::speak(said, true);
    return true;
  }
  void close() {
    if (core::Screen* p = parent()) p->remove_child();
  }
  core::InputAction& action_;
  bool append_, armed_ = false;
  int release_ = -1;   // the key taken (or Escape): the screen closes when it is let go
};

void capture(core::Screen& over, core::InputAction& action, bool append) {
  over.deepest()->push_child(std::make_unique<KeyCapture>(action, append));
}

// ---- the screen ----

// The tabs, alphabetical by their English names, after wotr-access's: each the category of the tree it shows.
constexpr std::string_view kTabs[] = {"input", "map", "ui"};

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
      else if (auto* k = dynamic_cast<st::Binding*>(s)) emit_binding(b, *k);
      else if (auto* c = dynamic_cast<st::Category*>(s)) {
        // a section or group under its name: a context, read on entering it, and a region
        b.set_region(core::Key("set:" + c->full_path() + "/" + c->key())).push_context(c->label());
        emit_category(b, *c);
        b.pop_context();
        b.set_region({});
      }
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

  // An action's keys (wotr-access's ModBinding): Enter takes a new key in place of them, Backspace offers adding one
  // or clearing them.
  void emit_binding(core::GraphBuilder& b, st::Binding& k) {
    st::Binding* kp = &k;
    b.add_item(id_of(k.full_path()),
               core::controls::key_binding([kp] { return kp->label(); }, [kp] { return keys_text(kp->action()); },
                                           [this, kp] { capture(*this, kp->action(), false); },
                                           [this, kp] {
                                             core::ChoiceScreen::open(*this, kp->label(),
                                                                      {loc::text("bind.option_add"), loc::text("bind.option_clear")}, -1,
                                                                      [this, kp](int i) {
                                                                        if (i == 0) capture(*this, kp->action(), true);
                                                                        if (i == 1) {
                                                                          kp->action().clear_bindings();
                                                                          speech::speak(loc::text("value.not_bound"), true);
                                                                        }
                                                                      });
                                           }));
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
  m.register_action(std::string(kOpen), loc::Message::localized("ui", "action." + std::string(kOpen)), core::InputCategory::Global, [] {
     if (act_on_current(kOpen)) return;
     g_open ? close() : open();
   }).bind(game::keys::F1 + 11);
  // only while the settings have focus (InputCategory::Settings): elsewhere Shift+Up and Shift+Down are free
  m.register_action(std::string(kEarlier), loc::Message::localized("ui", "action." + std::string(kEarlier)), core::InputCategory::Settings, [] { act_on_current(kEarlier); })
      .bind(game::keys::Up, false, true);
  m.register_action(std::string(kLater), loc::Message::localized("ui", "action." + std::string(kLater)), core::InputCategory::Settings, [] { act_on_current(kLater); })
      .bind(game::keys::Down, false, true);
}

void init(core::InputManager& m) {
  g_input = &m;
  g_tree.reset();
  tree();
}

void reset() {
  g_tree.reset();
  g_input = nullptr;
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
