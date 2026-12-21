// The hub: the in-game main screen (the map with the HUD around it), read as four stops instead of the HUD's
// panels: Character (the ruler, then the resources), Map (the map as a tree of places, app/map_view.h), In progress,
// and Screens (the mod's own screens with their counts, then the game's windows with their keys). Any other panel
// the HUD shows (the outliner) follows as a stop of its own, read the fallback's way, so nothing is unreachable.
// docs/design-notes.md, "The in-game hub". Coming back to it says only the row focus lands on.
#include <cstdlib>

#include "app/hud_rows.h"
#include "app/app.h"
#include "app/ingame.h"
#include "app/map_view.h"
#include "app/mod_screen.h"
#include "app/screens.h"
#include "app/speech.h"
#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/loc.h"
#include "core/message_builder.h"
#include "game/hud.h"
#include "game/keys.h"
#include "game/text.h"

namespace ck3::app {
namespace {

namespace keys = game::keys;

// The HUD's parts the hub reads itself. Any other surface that is not a window is read generically after them.
struct Part { const char* layer; const char* name; };
constexpr Part kHubParts[] = {
    {"bottom", "message_feed_widget"},   // the Messages screen (Ctrl+M)
    {"bottom", "bottom_bar"},
    {"hud_layer", "ingame_topbar"},
    {"hud_layer", "action_items"},       // the tips: the Alerts screen (Ctrl+A)
    {"top", "timeline_widget"},          // the date and speed: Shift+T; its buttons are shortcut holders
};
// Panels the hub never reads (the user, 2026-11-20): the coats of arms the map draws at realm capitals (the map's,
// moving with the camera), Raise All Armies (the Military window, F3, has it), the toast (the toast pop-up reads
// it), and the developer console and photo-mode screenshot tools.
constexpr Part kNotRead[] = {
    {"_layer_", "layer_hbox"},
    {"bottom", "meta_info"},
    {"toasts", "toast_container_widget"},
    {"console_layer", "console_window"},
    {"confirmation", "screenshotutils_window"},
    {"confirmation", "screenshot_map_window"},
};
bool hub_part(const game::Surface& s) {
  for (const Part& p : kHubParts)
    if (s.layer == p.layer && s.name == p.name) return true;
  for (const Part& p : kNotRead)
    if (s.layer == p.layer && s.name == p.name) return true;
  return false;
}

// The game's windows, by the game's own name for each and the key that opens it (gui/shortcuts.shortcuts; the
// letter ones with the mod's Ctrl, app/ingame.cpp). Enter runs that key's shortcut, with the game's own checks.
struct GameWindow {
  const char* name_key;   // the game's localization key for its name
  int key;
  bool ctrl, shift, alt;
  int game_key;           // the key the game's shortcut has
  unsigned game_mods;     // 1 Shift, 2 Ctrl, 4 Alt
  const char* action = nullptr;   // the mod's action for it (app/ingame.cpp), whose keys the player may have changed
  // The top bar's tab (hud.gui `main_tabs`) whose button opens the window, for a window the game's key does not open:
  // Enter clicks it. The activity list has no key of its own: Alt+A is `activity_shortcut`, which opens only an
  // activity already under way (hud.gui `activity_hud_button`, read 2026-12-21). (No row for the wars: the game's
  // `war_view`, Alt+W, is used by nothing, and the game has no list of wars; each war opens from the top bar.)
  const char* tab = nullptr;
};
constexpr GameWindow kWindows[] = {
    {"game_concept_character", keys::F1, false, false, false, keys::F1, 0},
    {"MY_REALM_BUTTON", keys::F1 + 1, false, false, false, keys::F1 + 1, 0},
    {"MILITARY_BUTTON", keys::F1 + 2, false, false, false, keys::F1 + 2, 0},
    {"COUNCIL_BUTTON", keys::F1 + 3, false, false, false, keys::F1 + 3, 0},
    {"TRADE_BUTTON", keys::F1 + 4, false, false, false, keys::F1 + 4, 0},
    {"COURT_BUTTON", keys::F1 + 5, false, false, false, keys::F1 + 5, 0},
    {"INTRIGUE_BUTTON", keys::F1 + 6, false, false, false, keys::F1 + 6, 0},
    {"FACTION_BUTTON", keys::F1 + 7, false, false, false, keys::F1 + 7, 0},
    {"DECISIONS_BUTTON", keys::F1 + 8, false, false, false, keys::F1 + 8, 0},
    {"HEADING_ENCYCLOPEDIA", keys::F1 + 9, false, false, false, keys::F1 + 9, 0},
    {"LEDGER_WINDOW_TITLE", keys::F1, false, true, false, keys::F1, 1},
    {"ROYAL_COURT", keys::F1 + 1, false, true, false, keys::F1 + 1, 1},
    // (the game's `government_hud`, Alt+F1, is used by nothing: the window opens from its tab, shown only to an
    // administrative or republican ruler)
    {"game_concept_government", keys::F1, false, false, true, keys::F1, 4, nullptr, "tab_government_administration"},
    {"game_concept_faith", keys::R, false, false, true, keys::R, 4},
    {"game_concept_culture", keys::T, false, false, true, keys::T, 4},
    {"ACTIVITY_LIST_BUTTON", keys::A, false, false, true, keys::A, 4, nullptr, "tab_activities"},
    {"game_concept_domicile", keys::A + 3, false, false, true, keys::A + 3, 4},   // D
    {"SITUATION_LIST_WINDOW_HEADER", keys::Digit0, true, false, false, keys::Digit0, 0, "window.situations"},
    {"TOGGLE_OUTLINER", keys::Q, true, false, false, keys::Q, 0, "window.outliner"},
    {"BUILD_QUEUE_WINDOW_TITLE", keys::Comma, true, false, false, keys::Comma, 0, "window.constructions"},
    {"FIND_CHARACTER", keys::C, true, false, false, keys::C, 0, "window.find_character"},
    {"FIND_TITLE", keys::V, true, false, false, keys::V, 0, "window.find_title"},
    {"MESSAGE_SETTINGS_WINDOW_NAME", keys::M, true, true, false, keys::M, 0, "window.message_settings"},
};

// The mod's screens, first in the Screens stop, each with how many things are in it.
// (each `name_key` is also the id of its action, app/ingame.cpp, whose keys are said)
struct ModEntry { const char* screen; const char* name_key; };
constexpr ModEntry kModScreens[] = {
    {"mod.alerts", "screen.alerts"},
    {"mod.messages", "screen.messages"},
    {"mod.resources", "screen.resources"},
    {"mod.in_progress", "screen.in_progress"},
};

// The keys of the mod's action `id` as the player has them, the first of them; `fallback` when it has none or there
// is no such action.
std::string keys_of(const char* id, const core::Chord& fallback) {
  const core::InputAction* a = id ? app::action(id) : nullptr;
  if (!a) return ingame::key_text(fallback);
  return a->bindings().empty() ? std::string() : ingame::key_text(a->bindings().front());
}

int shown_children_count(game::Widget under, std::string_view name) {
  const game::Widget w = under ? game::find(under, name) : nullptr;   // lint: any (a count when spoken; the screens find it)
  return w ? static_cast<int>(game::shown_children(w).size()) : 0;
}
// Every shown widget of this name under `w`.
int count_named(game::Widget w, std::string_view name) {
  return static_cast<int>(game::every_where(w, [name](game::Widget x) { return game::name(x) == name; }).size());
}
// How many things each of the mod's screens holds now; -1 = it has no count.
int count_of(std::string_view screen) {
  if (screen == "mod.alerts") {
    const game::Surface top = hud_rows::part("hud_layer", "ingame_topbar");
    int n = 0;
    if (game::is_widget(top.widget))
      n += shown_children_count(top.widget, "alert_items") + shown_children_count(top.widget, "diplomatic_items");
    const game::Surface tips = hud_rows::part("hud_layer", "action_items");
    if (game::is_widget(tips.widget))
      for (const game::Item& item : game::items(tips.widget))
        if (!item.label.empty()) { n += std::atoi(item.label.c_str()); break; }
    return n;
  }
  if (screen == "mod.messages") {
    const game::Surface feed = hud_rows::part("bottom", "message_feed_widget");
    return game::is_widget(feed.widget) ? count_named(feed.widget, "header") : 0;
  }
  return -1;
}

class HubScreen : public core::Screen {
 public:
  std::string_view key() const override { return "hub"; }
  // Up once the HUD shows the game: its top bar, and a date (a loaded game's HUD shows for a moment before its
  // texts are filled in; read then, the hub said "Fastest, Paused" without a date and then its rows twice).
  bool is_active() override {
    if (!game::hud::in_game()) {
      map_.reset();   // a game left: its places are not the next one's
      left_game_ = true;
      return false;
    }
    // Neither waits for a bar a mod renamed (game/hud.h): what the HUD lacks is said by build_checked.
    const bool up = hud_settled() && game::hud::shown() && game::hud::ready();
    if (up && left_game_) {   // a new game (the hub was off the stack since the last): it starts afresh
      left_game_ = false;
      if (screen_closed_) screen_closed_(this);
    }
    return up;
  }
  int layer() const override { return 1; }   // over the fallback's base screen, under every window
  bool wrap() const override { return true; }
  // Where focus was is kept while a window covers the hub, not from one game to the next (is_active): a game starts
  // on the Character stop, which lands there even when its panel fills in a frame after the map's (the walk found
  // focus where the last game left it, 2026-12-02).
  bool keep_state_on_pop() const override { return true; }
  core::Key initial_focus_stop() const override { return core::Key("character"); }
  // No name: arriving, and coming back from a window, says the row focus lands on (the user, 2026-11-20: not the
  // date and the pause, which Shift+T says).
  // Escape is the game's: the in-game menu.
  // The map's keys while focus is in the Map stop (app/map_view.h).
  std::vector<core::ScreenAction> actions() override {
    std::vector<core::ScreenAction> out = {
        {std::string(core::action_ids::Back), [] { keys::pass_to_game(keys::Escape); }}};
    for (core::ScreenAction& a : map_.actions(core::Key("map"))) out.push_back(std::move(a));
    return out;
  }
  std::vector<core::InputCategory> input_categories() const override {
    return {core::InputCategory::UI, core::InputCategory::Map};
  }
  void on_update() override { map_.update(core::Key("map")); }

  // What the hub reads of the HUD through build_checked (modelled_screen.h): a part gone is said in a first row.
  void build(core::GraphBuilder& b) override {
    build_checked(b, parts_, key(), [this, &b] { model(b); });
    // The bars the hub reads in part: what it does not (a mod's button on the top bar) is read in "Other". The feed,
    // the tips and the date's bar are other screens' and keys'.
    if (!b.empty())
      sweep(b, sweep_nodes_, {hud_rows::part("bottom", "bottom_bar"), hud_rows::part("hud_layer", "ingame_topbar")},
            key(), swept_);
  }

 private:
  bool left_game_ = true;   // no game since the hub was last up: the next one starts afresh
  void model(core::GraphBuilder& b) {
    character(b);
    map(b);
    b.begin_stop("in_progress").push_context(loc::text("section.in_progress"));
    hud_rows::add_in_progress(b, nodes_, parts_, "hub/in_progress/");
    b.pop_context();
    screens(b);
    others(b);
  }

  void add_items(core::GraphBuilder& b, const game::Surface& s, game::Widget under, const std::string& prefix) {
    if (!under) return;
    const std::vector<game::Item> items = game::items(under);
    for (std::size_t i = 0; i < items.size(); i++) {
      const std::string label = nodes_.label(items, i, current_frame());
      if (label.empty() || captions::is_caption(items, i)) continue;
      game::Item item = items[i];
      item.key = game::path(s.widget, item.widget);
      b.add_item(ItemNodes::id(item, prefix), nodes_.node(s, item, label));
      if (game::name(item.widget) == "faith_button") add_fulfillment(b, s, prefix);
    }
  }

  // Spiritual Fulfillment, after the rite: the game shows its button only while the mouse is over the rite's (hud.gui,
  // faith_button_container), or for a few seconds after a change or a load. While it is shown, add_items
  // reads it; hidden, it is read here, under the same identity. Its tooltip and its click need no mouse.
  void add_fulfillment(core::GraphBuilder& b, const game::Surface& s, const std::string& prefix) {
    const game::Widget box = parts_.find(s.widget, "faith_button_container");
    if (!box) return;
    parts_.expect(box, "progress_frame");
    for (game::Widget w : game::children(box)) {
      if (!game::hidden(w) || !game::is_button(w) || !game::find_any(w, "progress_frame")) continue;   // lint: any (expected above)
      game::Item item;
      item.widget = w;
      item.button = true;
      item.kind = game::Kind::Button;
      item.disabled = game::disabled(w);
      item.key = game::path(s.widget, w);
      const std::string label = nodes_.label(item, current_frame());
      if (!label.empty()) b.add_item(ItemNodes::id(item, prefix), nodes_.node(s, item, label));
    }
  }

  void character(core::GraphBuilder& b) {
    b.begin_stop("character").push_context(loc::text("section.character"));
    const game::Surface bar = hud_rows::part("bottom", "bottom_bar", parts_);
    if (game::is_widget(bar.widget)) {
      // The ruler: the portrait says nothing (its tooltip is off), so the name and age come from the text engine.
      const std::string name = hud_rows::engine("[GetPlayer.GetFullNameNoTooltip]");
      if (!name.empty()) {
        const std::string age = hud_rows::engine("[GetPlayer.GetAge]");
        const std::string label = age.empty() ? name : loc::text("hub.ruler", {{"name", name}, {"age", age}});
        if (const game::Widget portrait = parts_.find(bar.widget, "tutorial_highlight_bottom_left_portrait_button")) {
          game::Item item = game::describe(portrait, game::path(bar.widget, portrait));
          b.add_item(ItemNodes::id(item, "hub/"), nodes_.node(bar, item, label));
        } else {
          b.add_label(core::ControlId::structural(core::Key("hub/ruler")), [label] { return label; });
        }
      }
      add_items(b, bar, parts_.find(bar.widget, "side_bottom_left_tabs"), "hub/");
      if (const game::Widget left = parts_.find(bar.widget, "bottom_left_bar")) {
        add_items(b, bar, left, "hub/");
        if (const game::Widget stress = parts_.find(left, "stress_widget")) hud_rows::add_tip_row(b, nodes_, bar, stress, "hub/");
      }
    }
    const game::Surface top = hud_rows::part("hud_layer", "ingame_topbar", parts_);
    if (game::is_widget(top.widget))
      if (const game::Widget objective = parts_.find(top.widget, "ruler_objective_button")) {
        game::Item item = game::describe(objective, game::path(top.widget, objective));
        const std::string label = nodes_.label(item, current_frame());
        if (!label.empty()) b.add_item(ItemNodes::id(item, "hub/"), nodes_.node(top, item, label));
      }
    hud_rows::add_resources(b, nodes_, parts_, "hub/");
    b.pop_context();
  }

  // The map as a tree of places (app/map_view.h). The game's map-mode buttons are not read (the user, 2026-11-21:
  // kept for the free cursor to come).
  void map(core::GraphBuilder& b) {
    const game::Surface bar = hud_rows::part("bottom", "bottom_bar", parts_);
    b.begin_stop("map").push_context(loc::text("section.map"));
    map_.build(b, "hub/map/", game::is_widget(bar.widget) ? bar.widget : nullptr);
    b.pop_context();
    // The game's map-mode buttons are not read (above): each box of them, the debug modes among them too, is noted for
    // the sweep.
    if (game::is_widget(bar.widget))
      for (game::Widget w : game::every_where(bar.widget, [](game::Widget x) { return game::name(x).rfind("map_mode_", 0) == 0; }))
        b.note_reference(game::parent(w));
  }

  void screens(core::GraphBuilder& b) {
    // The top bar's window tabs and its outliner and constructions buttons are windows listed here by their keys; its
    // tips are the Alerts screen's (Ctrl+A). Noted for the sweep.
    const game::Surface top = hud_rows::part("hud_layer", "ingame_topbar");
    if (game::is_widget(top.widget))
      for (const char* n : {"main_tabs", "outliner_button", "build_queue_button_tutorial_uses_this", "alert_items"})
        b.note_reference(Parts::optional(top.widget, n));
    b.begin_stop("screens").push_context(loc::text("section.screens"));
    for (const ModEntry& e : kModScreens) {
      const std::string screen = e.screen, name_key = e.name_key;
      auto label = [screen, name_key] {
        core::MessageBuilder m;
        m.list_item().fragment(loc::text(name_key));
        if (const int n = count_of(screen); n >= 0) m.list_item().fragment(std::to_string(n));
        m.list_item().fragment(keys_of(name_key.c_str(), core::Chord{}));
        return m.build();
      };
      b.add_item(core::ControlId::structural(core::Key("hub/screen/" + screen)),
                 core::controls::button(label, [screen] { mod_screens::toggle(screen); }));
    }
    for (const GameWindow& w : kWindows) {
      const std::string name_key = w.name_key;
      if (game::localize(name_key).empty()) continue;   // not in this game
      const core::Chord chord{w.key, w.ctrl, w.shift, w.alt};
      const int game_key = w.game_key;
      const unsigned mods = w.game_mods;
      const char* action = w.action;
      const char* tab = w.tab;
      auto label = [name_key, chord, action, tab] {
        core::MessageBuilder m;
        m.list_item().fragment(hud_rows::engine(name_key));
        if (!tab) m.list_item().fragment(keys_of(action, chord));   // a window opened by its tab has no key
        return m.build();
      };
      auto open = [game_key, mods, tab] {
        if (tab) {   // the top bar's own button
          const game::Surface top = hud_rows::part("hud_layer", "ingame_topbar");
          const game::Widget box = game::is_widget(top.widget) ? Parts::optional(top.widget, tab) : nullptr;
          const game::Widget button = box ? game::first_where(box, [](game::Widget x) { return game::is_button(x); }) : nullptr;
          if (button && !game::disabled(button)) game::click(button);
          else speech::speak(loc::text("hub.unavailable"), true);
          return;
        }
        if (!keys::give_shortcut(game_key, mods)) speech::speak(loc::text("hub.unavailable"), true);
      };
      b.add_item(core::ControlId::structural(core::Key(std::string("hub/window/") + w.name_key)),
                 core::controls::button(label, open));
    }
    b.pop_context();
  }

  // Whatever else the HUD shows that is not a window (the outliner): as the fallback reads it.
  void others(core::GraphBuilder& b) {
    for (const game::Surface& s : surfaces_now()) {
      if (s.window || hub_part(s) || !game::is_widget(s.widget)) continue;
      const std::string key = "hub/other/" + s.layer + "/" + s.name;
      b.begin_stop(core::Key(key));
      add_items(b, s, s.widget, key + "/");
    }
  }

  ItemNodes nodes_{*this};
  ItemNodes sweep_nodes_{*this};
  std::string swept_;
  Parts parts_;
  MapView map_{*this, true, "map"};
};

class RowsScreen : public ModScreen {
 public:
  RowsScreen(std::string key, std::string name_key, bool resources)
      : ModScreen(std::move(key)), name_key_(std::move(name_key)), resources_(resources) {}
  std::string screen_name() const override { return loc::text(name_key_); }
  void model(core::GraphBuilder& b) override {
    b.begin_stop("rows");
    const std::string prefix = std::string(key()) + "/";
    auto wrap = [this](core::NodeVtablePtr vt) { return leaving(std::move(vt)); };
    if (resources_) hud_rows::add_resources(b, nodes_, parts(), prefix, wrap);
    else hud_rows::add_in_progress(b, nodes_, parts(), prefix, wrap);
  }
 private:
  std::string name_key_;
  bool resources_;
  ItemNodes nodes_{*this};
};

}  // namespace

void register_hub(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<HubScreen>());
  auto resources = std::make_unique<RowsScreen>("mod.resources", "screen.resources", true);
  auto in_progress = std::make_unique<RowsScreen>("mod.in_progress", "screen.in_progress", false);
  mod_screens::add(resources.get());
  mod_screens::add(in_progress.get());
  screens.register_screen(std::move(resources));
  screens.register_screen(std::move(in_progress));
}

}  // namespace ck3::app
