// The character window: the screen (character_window.h says what is where).
#include "app/character_window.h"

#include <memory>

#include "app/app.h"
#include "app/screens.h"
#include "core/controls.h"
#include "game/keys.h"

namespace ck3::app {

using game::Widget;
namespace controls = core::controls;

namespace {
constexpr const char* kLayer = "middle";
constexpr const char* kSurface = "character_window";
}  // namespace

CharacterWindowScreen::CharacterWindowScreen()
    : ModelledScreen("character_window", kLayer, kSurface),
      views_(rows_, [this](const std::string& key) { return toggle_of(key); },
             [this](const std::string& key) { return view_of(key); },
             {"traits", "titles", "claims", "diplomacy", "modifiers"}) {
  known_by({"CCharacterWindow"});
  also_known_by("CKillListWindow", kLayer, "kill_list");
}

std::string CharacterWindowScreen::screen_name() const {
  return game::speakable(game::localize("game_concept_character"));
}

void CharacterWindowScreen::on_update() {
  table_.update();
  const std::optional<core::Key> where = focused_stop();
  in_memories_ = where && *where == core::Key("memories");
  in_kills_ = where && *where == core::Key("kills");
  kills_table_.update();
  // A group whose full list the mod opened in the game (Modifiers, Titles, Claims) is closed again when focus leaves
  // its Tab-stop, so the window's lower half shows the tabs again.
  views_.leave(where);
  // Tab from the realm while a full list hid the tabs: the list is closed, and focus goes to the tabs once the game
  // shows them again (the model has seen the list hidden).
  if (tabs_next_ && !views_.closing()) {
    tabs_next_ = false;
    focus_stop(core::Key("tabs"));
  }
  // Another character in the same window (a courtier opened, a parent's portrait clicked): focus goes to their name,
  // as if the window had just opened.
  if (!shown_.empty() && shown_ != said_) {
    rows_.nodes().forget_tips();   // the same rows, other people
    if (!said_.empty() && main_id_) focus_row(*main_id_);
    said_ = shown_;
  }
}

std::vector<core::ScreenAction> CharacterWindowScreen::actions() {
  return {{std::string(core::action_ids::Back), [this] {
             const game::Surface m = in_kills_ ? kills_surface() : MemoriesPart::surface();
             const Widget close = (in_memories_ || in_kills_) && m.widget ? part(m.widget, "button_close") : nullptr;
             if (close && game::is_button(close)) game::click(close);
             else game::keys::pass_to_game(game::keys::Escape);
           }}};
}

bool CharacterWindowScreen::before_tab(int step) {
  if (step <= 0 || views_.expanded().empty() || views_.expanded_stop() != "realm") return false;
  const std::string key = views_.expanded();
  place_focus(core::ControlId::structural(core::Key(rows_.prefix() + "group:" + key)));   // its rows go: not said
  views_.collapse(key);
  tabs_next_ = true;
  return true;
}

void CharacterWindowScreen::on_pop() {
  ModelledScreen::on_pop();
  views_.reset();
  tabs_next_ = false;
}

void CharacterWindowScreen::model(core::GraphBuilder& b, const game::Surface& surface) {
  renamed_ = false;
  rows_.begin(surface, current_frame());
  const Widget window = surface.widget;
  const Widget main = need(window, "main_characters");
  const Widget info = need(window, "character_info");
  if (!main || !info) return;
  character_stop(b, window, main, info);
  realm_stop(b, window);
  tabs_stop(b, window);
  actions_stop(b, window, main);
  memories_stop(b);
  kills_stop(b);
}

// The memories window, while it is open: one more stop (memories.h). Opened by the Memories button, focus goes to the
// first memory; closed while focus was in it, focus goes back to the button.
void CharacterWindowScreen::memories_stop(core::GraphBuilder& b) {
  const game::Surface m = MemoriesPart::surface();
  const bool shown = m.widget != nullptr;
  if (shown && !memories_shown_ && memories_pressed_) memories_.land_on_first();
  if (shown) memories_pressed_ = false;
  if (!shown && memories_shown_ && was_in_memories_ && memories_button_) focus_row(*memories_button_);
  // Another character's memories (a name in one followed): the rows focus was on are gone; focus moves to their first
  // memory without a word, as the window's own move to the new character's name follows.
  const std::string whose = shown ? MemoriesPart::title(m) : std::string();
  if (shown && memories_shown_ && was_in_memories_ && whose != memories_title_ && !renamed_) memories_.land_on_first(true);
  memories_title_ = whose;
  memories_shown_ = shown;
  was_in_memories_ = in_memories_;
  if (shown) memories_.build(b, m, "memories", parts());
}

// The kill list (`kill_list`, beside the window), while it is open: one more stop, its title and the list as a table
// (character_table.h: how each died in place of age, relation, opinion). Opened by View Kills, focus goes to its
// first character; closed while focus was in it, back to the button.
game::Surface CharacterWindowScreen::kills_surface() {
  game::Surface s = surface_of("CKillListWindow", kLayer, "kill_list");
  if (s.widget && (!game::is_widget(s.widget) || game::hidden(s.widget))) s.widget = nullptr;
  return s;
}

void CharacterWindowScreen::kills_stop(core::GraphBuilder& b) {
  const game::Surface k = kills_surface();
  const bool shown = k.widget != nullptr;
  if (!shown && kills_shown_ && was_in_kills_ && kills_button_) focus_row(*kills_button_);
  kills_shown_ = shown;
  was_in_kills_ = in_kills_;
  if (!shown) return;
  const std::vector<CharacterTable::Found> lists = CharacterTable::find(k.widget);
  if (lists.empty()) return;
  b.begin_stop("kills");
  b.set_region(core::Key());
  const std::string title = part_text(k.widget, "header_text");
  if (!title.empty())
    b.add_item(core::ControlId::structural(core::Key("cw:kills:title")), controls::text([title] { return title; }));
  kills_table_.emit(b, k, lists.front(), "cw:kills", title);
  if (kills_pressed_) {
    if (const std::optional<core::ControlId> first = kills_table_.first_row()) focus_row(*first);
    kills_pressed_ = false;
  }
}

// ---- Actions ----

void CharacterWindowScreen::actions_stop(core::GraphBuilder& b, Widget window, Widget main) {
  b.begin_stop("actions");
  // The character's own buttons show only while the mouse is over the portrait (the portrait's state
  // `_mouse_hierarchy_enter` sets the variable that shows them, `_mouse_hierarchy_leave` clears it). The mod has no
  // mouse: it runs the enter state itself, CALLING THE ENGINE, once each time it finds them hidden, and the game then
  // shows them with each button's own conditions.
  const Widget portrait = part(main, "tutorial_highlight_main_character_button");
  const Widget own = part(main, "character_buttons");
  const Widget own_any = game::find_any(main, "character_buttons");   // lint: any (whether it is hidden: part() reports)
  if (own_any && game::hidden(own_any)) {
    if (!revealing_ && portrait) revealing_ = game::trigger_state(portrait, "_mouse_hierarchy_enter");
  } else {
    revealing_ = false;
  }
  // The character's own buttons (customize, memories, lifestyle, inventory), the kill list, then the window's (pin,
  // back, me, close). The debug mode's buttons among the window's (window_character.gui's `extra_buttons`, shown
  // only in debug mode) have no names and are left out: noted, so the sweep leaves them too.
  std::vector<Widget> buttons;
  if (const Widget close = part(window, "button_close"))
    if (const Widget controls = game::parent(close))
      for (Widget k : game::shown_children(controls))
        if (game::is_button(k) && game::name(k).empty()) b.note_reference(k);
  if (own)
    for (const game::Item& it : game::items(own))
      if (it.button) buttons.push_back(it.widget);
  for (const char* n : {"open_kill_list", "open_royal_court", "button_pin", "button_back", "button_me", "button_close"})
    if (const Widget w = part(window, n))
      buttons.push_back(game::is_button(w) ? w : game::first_where(w, [](Widget x) { return game::is_button(x); }));
  for (Widget w : buttons) {
    if (!w) continue;
    game::Item item = rows_.item_of(w);
    const std::string label = rows_.nodes().label(item, rows_.frame());
    // Customize, memories and lifestyle are a round frame with the button that does it inside (window_character.gui:
    // the outer `button_normal` has the tooltip, its last inner button the onclick); pressing the frame does nothing.
    // Inventory's frame is its button.
    const std::string n = game::name(w);
    if (n == "open_barbershop" || n == "open_memories" || n == "open_focus_button" || n == "open_kill_list") {
      Widget inner = nullptr;
      for (Widget k : game::shown_children(w))
        if (game::is_button(k)) inner = k;
      if (inner) {
        game::Item press = rows_.item_of(inner);
        press.kind = game::Kind::Button;
        press.button = true;
        press.disabled = game::disabled(inner);
        RowExtras extras;
        extras.tooltip_from = w;
        if (n == "open_kill_list" || n == "open_memories") {
          // Pressed: the kill list or the memories open as this window's last stop, and focus goes to the first
          // character or memory in them.
          core::NodeVtablePtr vt = rows_.row(press, label, extras);
          auto click = vt->on_activate;
          const bool kills = n == "open_kill_list";
          vt->on_activate = [this, click, kills] {
            (kills ? kills_pressed_ : memories_pressed_) = true;
            if (click) click();
          };
          std::optional<core::ControlId>& button = kills ? kills_button_ : memories_button_;
          button = rows_.id(press);
          if (!label.empty()) b.add_item(*button, vt);
          continue;
        }
        rows_.add(b, press, label, extras);
        continue;
      }
    }
    rows_.add(b, item, label);
  }
}

void register_character_window(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<CharacterWindowScreen>());
}

}  // namespace ck3::app
