#include "app/app.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>

#include "app/announcer.h"
#include "app/dropdown_list.h"
#include "app/ingame.h"
#include "app/map_view.h"
#include "app/mod_settings.h"
#include "core/graph_announcer.h"
#include "app/mod_screen.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/snapshot.h"
#include "app/speech.h"
#include "app/surface_screen.h"
#include "app/text_entry.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/loc.h"
#include "core/input.h"
#include "core/navigator.h"
#include "core/screen.h"
#include "game/character_list.h"
#include "game/gui.h"
#include "game/hud.h"
#include "game/scan.h"
#include "game/views.h"
#include "game/keys.h"
#include "host.h"

namespace ck3::app {
namespace {

using core::InputCategory;
namespace keys = game::keys;

struct App {
  const Services* sv = nullptr;
  int frame = 0;
  bool keys_installed = false;
  core::ScreenManager screens;
  core::InputManager input;
  std::unique_ptr<core::GraphNavigator> nav;
  int snapshot_begun = 0;                       // the frame `snapshot begin` came in
  // What each part of the tick cost, over the last 120 ticks (`core ticks`): where a slow tick goes.
  static constexpr int kPhases = 5;
  double phase_ms[kPhases][120] = {};
  std::chrono::steady_clock::time_point phase_at;
  std::optional<core::ControlId> scrolled_to;   // the focus the game's lists were last scrolled for
  std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now(), last_tick = started;
};
std::unique_ptr<App> g;

// The navigation keys (README.md lists them for players). Labels for the key settings come when that screen does.
void register_actions(core::InputManager& m) {
  namespace ui = core::ui_actions;
  struct Bind { std::string_view id; int key; bool ctrl, shift, repeat; };
  static const Bind kBinds[] = {
      {ui::Up, keys::Up, false, false, true},        {ui::Down, keys::Down, false, false, true},
      {ui::Left, keys::Left, false, false, true},    {ui::Right, keys::Right, false, false, true},
      {ui::Next, keys::Tab, false, false, true},     {ui::Prev, keys::Tab, false, true, true},
      {ui::Home, keys::Home, false, false, false},   {ui::End, keys::End, false, false, false},
      {ui::RegionPrev, keys::Up, true, false, false}, {ui::RegionNext, keys::Down, true, false, false},
      {ui::Activate, keys::Return, false, false, false}, {ui::Activate, keys::KeypadEnter, false, false, false},
      {ui::Secondary, keys::Backspace, false, false, false}, {ui::Secondary, keys::Delete, false, false, false},
      {ui::Back, keys::Escape, false, false, false},
      {ui::Tooltip, keys::Space, false, false, false},
  };
  for (const Bind& b : kBinds) {
    core::InputAction* a = m.find(b.id);
    if (!a) a = &m.register_action(std::string(b.id), loc::Message::localized("ui", "action." + std::string(b.id)), InputCategory::UI);
    a->bind(b.key, b.ctrl, b.shift, false);
    if (b.repeat) a->repeating();
  }
}

// The mod scrolls for the player: when focus lands on a row that sits in one of the game's scrolling lists, the
// list is scrolled to show it, so what is on screen is what is being read and nobody presses a scroll button.
void follow_focus() {
  const std::optional<core::ControlId> focus = g->nav->focused_id();
  if (!focus) { g->scrolled_to.reset(); return; }
  if (g->scrolled_to && *g->scrolled_to == *focus) return;
  g->scrolled_to = focus;
  const game::Widget w = const_cast<game::Widget>(focus->reference());
  if (w && game::is_widget(w)) game::scroll_into_view(w);
  else if (!w) g->nav->reveal_focused();   // a row of the game's data: it knows how to bring itself into view
}

}  // namespace

void start(const Services* sv) {
  g = std::make_unique<App>();
  g->sv = sv;
  // An icon-only concept ("dread_i") is named by its concept without the suffix, as the game's localization has it
  // ("game_concept_dread": "Dread"; read live 2026-12-20). game::localize is empty while the GUI layer is off.
  core::set_concept_name([](std::string_view key) {
    key.remove_suffix(key.ends_with("_i") ? 2 : 0);
    return game::localize("game_concept_" + std::string(key));
  });
  // An icon that is the whole of a link (`TOOLTIP:VASSAL_STANCE,courtly` around `courtly_icon`): the game's name
  // for the key, when the key is a localization of its own ("courtly": "Courtly"; read live 2026-12-20) that needs
  // no evaluating (a "[...]" or "$...$" in it would be said as written).
  core::set_link_name([](std::string_view, std::string_view key) {
    const std::string name = game::localize(std::string(key));
    return name.find_first_of("[$") == std::string::npos ? name : std::string();
  });
  // A requirement's mark, the only sign whether it is met (gui/shared/texticons_trigger.gui; "_inactive" is the
  // same mark greyed).
  core::set_icon_name([](std::string_view icon) {
    if (icon.starts_with("trigger_pass")) return loc::text("icon.met");
    if (icon.starts_with("trigger_fail")) return loc::text("icon.not_met");
    return std::string();
  });
  core::set_amount_icon_name([](std::string_view icon) {
    // A resource's icon written before its amount ("prestige_icon" and "100" in a war's cost, the only word for what
    // is paid): the resource's game concept, as its own tooltip names it ("Prestige"). Only the resources the top
    // bar shows (docs/game-facts.md, Resources), and a rite's divergence (a holy order's rite in the Faith window): other
    // icons in text stand beside words that say the same. Asked each
    // time, as the link names are (a snapshot records what the game answered).
    std::string n(icon);
    if (n.ends_with("_icon")) n.resize(n.size() - 5);
    else if (n.starts_with("icon_")) n.erase(0, 5);
    static const char* const kResources[] = {"gold", "prestige", "piety", "influence", "renown", "provisions",
                                              "herd", "treasury", "barter_goods", "divergence"};   // divergence: a rite's, before its number
    if (std::find(std::begin(kResources), std::end(kResources), n) == std::end(kResources)) return std::string();
    const std::string word = game::speakable(game::localize("game_concept_" + n));
    return word.find_first_of("[$") == std::string::npos ? word : std::string();
  });
  g->nav = std::make_unique<core::GraphNavigator>(core::NavigatorHost{
      [](std::string_view text, bool interrupt) { speech::speak(text, interrupt); },
      {},                         // no landing sound of the mod's own yet
      [] { return true; },        // the mod owns the keyboard wherever a screen says so; there is no separate focus mode
      [] { return g ? g->frame : 0; },
      {},
      [](std::string_view m) { if (g) g->sv->log("core: %.*s", static_cast<int>(m.size()), m.data()); }});
  core::Screen::set_host([](std::string_view text) { speech::speak(text, false); },
                         [](core::Screen* s) { if (g && g->nav) g->nav->screen_closed(s); });
  g->screens.set_navigator([](core::Screen* s) { if (g) g->nav->attach(s); }, [] { if (g) g->nav->ensure_focus(); });
  register_actions(g->input);
  ingame::register_actions(g->input);
  register_event_keys(g->input);
  map_view::register_keys(g->input);
  mod_settings::register_keys(g->input);
  mod_settings::init(g->input);   // after every action: the keys a player chose replace the defaults
  // the UI tab's role and position announcements (mod_settings.h): parts the player turned off are not said
  core::GraphAnnouncer::part_filter = [](const core::ControlType*, const core::NodeAnnouncement& a) {
    namespace k = core::announcement_kinds;
    if (a.kind == k::kRole) return mod_settings::announces("role");
    if (a.kind == k::kPosition) return mod_settings::announces("position");
    return true;
  };
  register_screens(g->screens);
  std::string error;
  g->keys_installed = keys::install(sv, &error);
  if (!g->keys_installed) sv->log("core: the keyboard layer is off: %s", error.c_str());
}

void tick() {
  if (!g || !game::ready()) return;
  g->frame++;
  const auto now = std::chrono::steady_clock::now();
  const double seconds = std::chrono::duration<double>(now - g->started).count();
  const double dt = std::chrono::duration<double>(now - g->last_tick).count();
  g->last_tick = now;

  // `core ticks`: the cost of each part, measured with the clock as `core status` measures the whole (lint: CLOCKS)
  g->phase_at = now;
  auto phase = [](int i) {
    const auto t = std::chrono::steady_clock::now();
    g->phase_ms[i][g->frame % 120] = std::chrono::duration<double, std::milli>(t - g->phase_at).count();
    g->phase_at = t;
  };
  keys::begin_frame();
  if (g->frame % 3 == 1 || surfaces_stale()) update_surfaces(g->screens, g->frame);   // the windows showing: about 20 times a second
  dropdown_list::tick();
  phase(0);
  // A screen that reads the keys itself (typing into a text field) may end on this frame's key. That key is then
  // spent: the screen beneath must not also take it as its own (the Escape that ends typing would close the window).
  core::Screen* before = g->screens.current();
  const bool keys_spent = before && before->captures_raw_input();
  const bool capturing = before && before->captures_all_keys();
  g->screens.tick();
  phase(1);
  keys::set_owner(g->screens.owns_keyboard());
  follow_focus();
  phase(2);

  core::Screen* current = g->screens.current();
  const bool typing = keys_spent || (current && current->captures_raw_input());
  const bool in_game = game::hud::in_game();
  ingame::update_keys(g->input, in_game, typing);
  announcer::tick(in_game && hud_settled() && game::hud::shown() && game::hud::ready());
  phase(3);
  if (capturing || (current && current->captures_all_keys())) {   // a new key being taken: no key does anything else
    g->input.set_live_categories({});
    return;
  }
  if (typing) {   // the navigation stands down; the keys that work everywhere (the mod's screens) still do
    g->input.set_live_categories({});
    g->input.tick(seconds, keys::source(), {});
    ingame::tick();
    return;
  }
  std::vector<InputCategory> live = g->screens.live_categories();
  if (in_game) live.push_back(InputCategory::InGame);
  g->input.set_live_categories(std::move(live));
  g->input.tick(seconds, keys::source(), [](core::InputAction& a) { return g->nav->on_action(a.key()); });
  ingame::tick();

  core::TypeaheadInput typed;
  typed.typed = keys::typed();
  typed.ctrl = keys::source().ctrl() || keys::source().other();
  typed.alt = keys::source().alt();
  typed.shift = keys::source().shift();
  typed.escape_pressed = keys::escape_pressed();
  typed.up_held = keys::source().held(keys::Up);
  typed.down_held = keys::source().held(keys::Down);
  typed.dt = dt;
  g->nav->tick_typeahead(typed);
  phase(4);
}

void stop() {
  if (!g) return;
  if (g->keys_installed) keys::remove();
  dropdown_list::reset();
  mod_settings::reset();
  core::GraphAnnouncer::part_filter = {};
  text_entry::reset();
  ingame::reset();
  announcer::reset();
  mod_screens::reset();
  reset_surfaces();
  core::Screen::set_host({}, {});
  g.reset();
  core::Screen::drain_retired();
}

void focus_row(const core::ControlId& id) {
  if (g && g->nav) g->nav->focus_node(id, true);
}

std::optional<core::Key> focused_stop() {
  return g && g->nav ? g->nav->focused_stop_key() : std::nullopt;
}

std::optional<core::ControlId> focused_row() {
  return g && g->nav ? g->nav->focused_id() : std::nullopt;
}

void place_focus(const core::ControlId& id) {
  if (g && g->nav) g->nav->focus_node(id, false);
}

void focus_stop(const core::Key& stop) {
  if (g && g->nav) g->nav->focus_stop(stop);
}

std::vector<std::string> bindings() {
  std::vector<std::string> out;
  if (!g) return out;
  for (const auto& a : g->input.actions())
    for (const core::Chord& c : a->bindings())
      out.push_back(a->key() + "|" + std::to_string(c.key) + "|" + (c.ctrl ? "1" : "0") + "|" + (c.shift ? "1" : "0") +
                    "|" + (c.alt ? "1" : "0"));
  return out;
}

core::Screen* current_screen() { return g ? g->screens.current() : nullptr; }

bool act_on_current(std::string_view id) {
  core::Screen* s = g ? g->screens.current() : nullptr;
  return s && s->invoke_action(id);
}

const core::InputAction* action(std::string_view id) { return g ? g->input.find(id) : nullptr; }

std::string folder() { return g && g->sv && g->sv->dir ? std::string(g->sv->dir) : std::string(); }

void log_line(const std::string& line) {
  if (g && g->sv) g->sv->log("core: %s", line.c_str());
}

bool command(const std::string& name, const std::string& arg, void* sink) {
  if (!g) return false;
  const Services* sv = g->sv;
  if (name == "snapshot") {
    // `begin`, then (a few ticks later) `write NAME`: app/snapshot.h
    if (arg == "begin") {
      snapshot::begin();
      g->snapshot_begun = g->frame;
      sv->out(sink, "recording the game's answers; `snapshot write NAME` once the mod has run a few ticks\n");
      return true;
    }
    if (arg.rfind("write ", 0) == 0) {
      const std::string snap = arg.substr(6);
      if (!snapshot::recording()) { sv->out(sink, "not begun: `snapshot begin` first\n"); return true; }
      // The first render after `begin` asks the game everything again (game/record.h, generation); the reading
      // below asks what the rows say.
      if (g->frame - g->snapshot_begun < 3) { sv->out(sink, "not yet: the mod has not run three ticks since begin\n"); return true; }
      snapshot::ModState mod;
      mod.reading = g->nav->dump(true);
      // Asked too, so that a replay of a later version of the code finds them answered: every screen's name, and
      // the tooltip of every button shown (what a screen most often comes to ask that it did not ask before).
      const auto asking = std::chrono::steady_clock::now();
      for (core::Screen* s : g->screens.stack()) (void)s->screen_name();
      int tips = 0;
      for (const game::Surface& s : game::surfaces()) {
        for (game::Widget w : game::every_where(s.widget, [](game::Widget x) { return game::is_button(x); })) {
          (void)game::tooltip(w);
          ++tips;
        }
        // Every list of characters and what is in it: a screen beneath the one focused (a list's filter window over
        // the character window) is not built, and its lists would be unknown to the replay.
        if (game::character_list::available())
          for (game::Widget grid : game::every_where(s.widget, [](game::Widget x) { return game::is_grid(x); }, 80))
            if (game::character_list::is_character_grid(grid)) {
              (void)game::character_list::entries(grid);
              (void)game::character_list::sort_keys(grid);
            }
      }
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - asking).count();
      for (core::Screen* s : g->screens.stack()) mod.screens.emplace_back(s->key());
      if (core::Screen* c = g->screens.current()) mod.current = std::string(c->key());
      if (const auto f = g->nav->focused_id()) mod.focused_row = f->structural_key().text();
      mod.mod_screens = mod_screens::open_keys();
      mod.language = loc::current().language();
      mod.map_place = map_view::place();
      mod.settings_screen = mod_settings::state();
      mod.settings = mod_settings::file_text();
      const std::string folder = std::string(sv->dir) + "/snapshots";
      std::error_code ec;
      std::filesystem::create_directories(folder, ec);
      const std::string path = folder + "/" + snap + ".json";
      std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);   // "new/main_menu"
      const std::string error = snapshot::write(path, mod);
      sv->out(sink, "%s (%d tooltips asked in %.0f ms)\n", error.empty() ? ("written " + path).c_str() : error.c_str(), tips, ms);
      return true;
    }
    sv->out(sink, "snapshot begin | snapshot write NAME\n");
    return true;
  }
  if (name == "map_place") {
    // `map_place` says where the Map stop stands ("t617"); `map_place r498` puts it there (dev only)
    if (!arg.empty()) map_view::restore(arg);
    sv->out(sink, "%s\n", map_view::place().c_str());
    return true;
  }
  if (name == "map_regions") {
    const std::string text = map_view::describe_regions();
    for (std::size_t from = 0; from < text.size();) {
      std::size_t to = text.find('\n', from);
      to = to == std::string::npos ? text.size() : to + 1;
      sv->out(sink, "%.*s", static_cast<int>(to - from), text.data() + from);
      from = to;
    }
    return true;
  }
  if (name == "ticks") {
    // what each part of the tick cost over the last 120: average and worst
    static const char* const kNames[] = {"surfaces", "screens (build, announce)", "focus follows", "in-game keys, announcer",
                                         "input, type-ahead"};
    for (int i = 0; i < App::kPhases; ++i) {
      double total = 0, worst = 0;
      for (double ms : g->phase_ms[i]) { total += ms; worst = ms > worst ? ms : worst; }
      sv->out(sink, "%-28s %.3f ms average, %.2f ms worst\n", kNames[i], total / 120, worst);
    }
    return true;
  }
  if (name == "fail_screen") {
    ModelledScreen::fail_on_request(arg);
    sv->out(sink, arg.empty() ? "no screen fails on request\n" : "the screen %s reports a missing part from now on (`fail_screen` with no name ends it)\n", arg.c_str());
    return true;
  }
  if (name == "key") {
    // "up", "ctrl+down", "cmd+down", "shift+tab"
    std::string rest = arg;
    bool ctrl = false, shift = false, alt = false, cmd = false;
    for (std::size_t plus; (plus = rest.find('+')) != std::string::npos; rest = rest.substr(plus + 1)) {
      const std::string mod = rest.substr(0, plus);
      if (mod == "ctrl") ctrl = true; else if (mod == "shift") shift = true; else if (mod == "alt") alt = true;
      else if (mod == "cmd") cmd = true;
    }
    const int code = keys::by_name(rest);
    sv->out(sink, "%s\n", keys::push(code, ctrl, shift, alt, cmd) ? "pushed" : "unknown key or the keyboard layer is off");
    return true;
  }
  if (name == "shortcut") {
    // "t", "pageup", "space", "shift+s": the game's own shortcut for the key, given on purpose (keys::give_shortcut)
    std::string rest = arg;
    unsigned mods = 0;
    for (std::size_t plus; (plus = rest.find('+')) != std::string::npos; rest = rest.substr(plus + 1)) {
      const std::string mod = rest.substr(0, plus);
      mods |= mod == "shift" ? 1u : mod == "ctrl" ? 2u : mod == "alt" ? 4u : mod == "cmd" ? 8u : 0u;
    }
    const int code = keys::by_name(rest);
    if (code < 0) { sv->out(sink, "unknown key\n"); return true; }
    sv->out(sink, "%s\n", keys::give_shortcut(code, mods) ? "a shortcut took it" : "no shortcut took it");
    return true;
  }
  if (name == "tags") {
    // "text@message_feed_widget": the tooltip-kind tags in the first shown text of that name (under that ancestor)
    const std::size_t at = arg.find('@');
    game::Widget under = game::root();
    if (at != std::string::npos && under) under = game::find(under, arg.substr(at + 1));   // lint: any (a dev command)
    const game::Widget text = under ? game::find(under, arg.substr(0, at)) : nullptr;   // lint: any (a dev command)
    if (!text) { sv->out(sink, "no such text shown\n"); return true; }
    const std::vector<std::string> tags = game::text_tags(text);
    if (tags.empty()) sv->out(sink, "no tags found\n");
    for (const std::string& t : tags) sv->out(sink, "%s\n", t.c_str());
    return true;
  }
  if (name == "type") {
    sv->out(sink, "%s\n", keys::push_text(arg) ? "pushed" : "not pushed");
    return true;
  }
  if (name == "nav") {
    // line by line: one call to the loader's printer carries at most 8 KB
    const std::string dump = g->nav->dump(arg == "contexts");   // `contexts`: with what each row is under
    for (std::size_t from = 0; from < dump.size();) {
      std::size_t to = dump.find('\n', from);
      to = to == std::string::npos ? dump.size() : to + 1;
      sv->out(sink, "%.*s", static_cast<int>(to - from), dump.data() + from);
      from = to;
    }
    return true;
  }
  if (name == "sweep") {   // dev: `sweep off` leaves the sweep out (to measure its cost), `sweep on` puts it back
    set_sweeping(arg != "off");
    sv->out(sink, "the sweep is %s\n", arg == "off" ? "off" : "on");
    return true;
  }
  if (name == "views") {   // each view the screens may know their windows by, and the surface its window is
    static const char* const kClasses[] = {
        "CFrontEndMainView", "CJominiFrontEndMultiplayerView", "CFrontEndLoadView", "CFrontEndGameSetupView",
        "CFrontEndMpGameSetupView", "CJominiFrontEndCreditsView", "CFrontendIronmanSaveGameWindow", "CArmyWindow",
        "CCharacterWindow", "CCharacterInteractionMenuWindow", "CGrantTitlesInteractionWindow",
        "CRevokeTitleInteractionWindow", "CPauseMenu", "CLoadIngameWindow", "CSaveGameWindow",
        "CResignConfirmationWindow", "CTutorialWindow", "CKillListWindow", "CMemoriesWindow", "CMessagePopupWindow",
        "CToastMessageHandler", "settings", "game_rules", "encyclopedia", "achievements", "join_game", "lobby", "account",
        "events", "dialogs"};
    std::vector<std::string_view> classes(std::begin(kClasses), std::end(kClasses));
    if (arg == "all")   // every in-game view of the binding; only those with a window shown, `all hidden` every one
      for (std::string_view c : game::views::ingame_classes())
        if (std::find(classes.begin(), classes.end(), c) == classes.end()) classes.push_back(c);
    for (std::string_view cls : classes) {
      const std::optional<std::vector<game::Widget>> ws = game::views::windows(cls);
      std::string where = !ws ? "cannot be known" : ws->empty() ? "no window" : "";
      for (const game::Widget w : ws ? *ws : std::vector<game::Widget>{}) {
        const game::Widget up = game::parent(w);
        where += (where.empty() ? "" : " | ") + game::name(w) + " (" + game::class_name(w) + ") in " +
                 (up ? game::name(up) : std::string("?")) + (game::hidden(w) ? ", hidden" : "");
        for (const game::Surface& sf : surfaces_now()) {
          if (sf.widget == w) where += "; IS the surface " + sf.layer + "/" + sf.name;
          else if (game::is_under(w, sf.widget)) where += "; under the surface " + sf.layer + "/" + sf.name;
          else if (game::is_under(sf.widget, w)) where += "; over the surface " + sf.layer + "/" + sf.name;
        }
      }
      sv->out(sink, "%s: %s\n", std::string(cls).c_str(), where.c_str());
    }
    return true;
  }
  if (name == "screens") {
    for (core::Screen* s : g->screens.stack())
      sv->out(sink, "%s layer %d%s\n", std::string(s->key()).c_str(), s->layer(), s->deepest() != s ? " (has a child screen)" : "");
    core::Screen* current = g->screens.current();
    for (const std::string& gave_up : ModelledScreen::give_ups()) sv->out(sink, "gave up: %s\n", gave_up.c_str());
    sv->out(sink, "current: %s; the mod %s the keyboard\n", current ? std::string(current->key()).c_str() : "(none)",
            g->screens.owns_keyboard() ? "owns" : "does not own");
    return true;
  }
  return false;
}

}  // namespace ck3::app
