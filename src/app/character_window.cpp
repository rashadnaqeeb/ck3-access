// The character window (`character_window` in the `middle` layer; game/gui/window_character.gui), F1 for the
// player's own character and the window every character opens in.
//
// From the picture (2026-11-20, the player's ruler, Family tab): at the top the portrait, with the spouse (or "Find
// Spouse") beside it and the heir in a small portrait at the right; under it the name with the age and "This is you";
// a row of trait icons; the skills as numbers under small icons (diplomacy, martial, stewardship, intrigue, learning,
// then prowess and dread), the faith and the culture; the house's coat of arms. Then the realm: gold, prestige,
// piety, domain, soldiers; the primary title's coat of arms with its name and "Feudal Realm"; "3 Titles" and "1
// Claim" with small coats of arms. Then four tabs (Family 7, Relationships 0, Courtiers 18, Subjects 4) and the
// chosen tab: portraits under headings (Parents, Grandparents, Secondary Spouses, Children, Siblings), or the
// courtiers' list.
//
// Four Tab-stops (the user, 2026-11-20):
//  - Character: the character (name and age, then how they relate to you), the people around them (spouse, heir,
//    liege...), the traits (a closed group), the skills on one row, faith, culture, house, the modifiers (a group).
//  - Realm: the resources, the primary title and government, the titles and the claims (closed groups).
//  - The tabs: the tab buttons, then the chosen tab: people under their headings (each a region), or a list of
//    characters as a table (app/character_table.h).
//  - Actions: the window's own buttons (customize, memories, lifestyle, inventory, kill list, pin, close...).
// A person reads "name, age", then how they relate to you, then their opinion: Enter opens their character,
// Backspace their interactions (the portrait's right-click), Space their tooltip.
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_set>

#include "app/app.h"
#include "app/character_table.h"
#include "app/memories.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "game/keys.h"
#include "core/message_builder.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

constexpr const char* kLayer = "middle";
constexpr const char* kSurface = "character_window";

bool is_portrait(Widget w) { return game::class_name(w) == "CGuiPortraitButton"; }

// "+100", "-8": an opinion as the game prints it beside a portrait.
bool is_opinion(const std::string& s) {
  if (s == "0") return true;   // an opinion of nothing has no sign (seen: "0, button, Atabeg Qawurd...")
  if (s.size() < 2 || (s[0] != '+' && s[0] != '-')) return false;
  for (std::size_t i = 1; i < s.size(); ++i)
    if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
  return true;
}

void texts_under(Widget w, std::vector<Widget>& out, int depth = 0) {
  if (depth > 12 || game::hidden(w)) return;
  if (game::is_text(w)) { out.push_back(w); return; }
  for (Widget k : game::children(w)) texts_under(k, out, depth + 1);
}

void portraits_under(Widget w, std::vector<Widget>& out, int depth = 0) {
  if (depth > 20 || game::hidden(w)) return;
  if (is_portrait(w)) { out.push_back(w); return; }
  for (Widget k : game::children(w)) portraits_under(k, out, depth + 1);
}

class CharacterWindowScreen : public ModelledScreen {
 public:
  CharacterWindowScreen() : ModelledScreen("character_window", kLayer, kSurface) { also_claim(kLayer, "kill_list"); }
  core::Key initial_focus_stop() const override { return core::Key("character"); }
  // The window has no title of its own: it is the character's, whose name is its first row.
  std::string screen_name() const override { return game::speakable(game::localize("game_concept_character")); }
  void on_update() override {
    table_.update();
    const std::optional<core::Key> where = focused_stop();
    in_memories_ = where && *where == core::Key("memories");
    in_kills_ = where && *where == core::Key("kills");
    kills_table_.update();
    // A group whose full list the mod opened in the game (Modifiers, Titles, Claims) is closed again when focus leaves
    // its Tab-stop, so the window's lower half shows the tabs again.
    if (!expanded_key_.empty()) {
      const std::optional<core::Key> stop = focused_stop();
      if (stop && *stop != core::Key(expanded_stop_)) collapse_view(expanded_key_);
    }
    // Tab from the realm while a full list hid the tabs: the list is closed, and focus goes to the tabs once the
    // game shows them again (the model has seen the list hidden).
    if (tabs_next_ && closing_key_.empty()) {
      tabs_next_ = false;
      focus_stop(core::Key("tabs"));
    }
    // Another character in the same window (a courtier opened, a parent's portrait clicked): focus goes to their
    // name, as if the window had just opened.
    if (!shown_.empty() && shown_ != said_) {
      if (!said_.empty() && main_id_) focus_row(*main_id_);
      said_ = shown_;
    }
  }

  // Escape in the memories closes them (their own Close), and focus goes back to the Memories button; elsewhere it
  // is the game's (the window closes).
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [this] {
               const game::Surface m = in_kills_ ? kills_surface() : MemoriesPart::surface();
               const Widget close = (in_memories_ || in_kills_) && m.widget ? game::find(m.widget, "button_close") : nullptr;
               if (close && game::is_button(close)) game::click(close);
               else game::keys::pass_to_game(game::keys::Escape);
             }}};
  }

  // The memories window, while it is open: one more stop (memories.h). Opened by the Memories button, focus goes to
  // the first memory; closed while focus was in it, focus goes back to the button.
  void memories_stop(core::GraphBuilder& b) {
    const game::Surface m = MemoriesPart::surface();
    const bool shown = m.widget != nullptr;
    if (shown && !memories_shown_ && memories_pressed_) memories_.land_on_first();
    if (shown) memories_pressed_ = false;
    if (!shown && memories_shown_ && was_in_memories_ && memories_button_) focus_row(*memories_button_);
    // Another character's memories (a name in one followed): the rows focus was on are gone; focus moves to their
    // first memory without a word, as the window's own move to the new character's name follows.
    const std::string whose = shown ? MemoriesPart::title(m) : std::string();
    if (shown && memories_shown_ && was_in_memories_ && whose != memories_title_ && !renamed_) memories_.land_on_first(true);
    memories_title_ = whose;
    memories_shown_ = shown;
    was_in_memories_ = in_memories_;
    if (shown) memories_.build(b, m, "memories");
  }

  // The kill list (`kill_list`, beside the window), while it is open: one more stop, its title and the list as a
  // table (character_table.h: how each died in place of age, relation, opinion). Opened by View Kills, focus goes
  // to its first character; closed while focus was in it, back to the button.
  static game::Surface kills_surface() {
    game::Surface s = showing(kLayer, "kill_list");
    if (s.widget && (!game::is_widget(s.widget) || game::hidden(s.widget))) s.widget = nullptr;
    return s;
  }
  void kills_stop(core::GraphBuilder& b) {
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
    std::string title;
    if (const Widget t = game::find(k.widget, "header_text"); t && game::is_text(t)) title = game::speakable(game::raw_text(t));
    if (!title.empty()) {
      b.add_item(core::ControlId::structural(core::Key("cw:kills:title")), controls::text([title] { return title; }));
    }
    kills_table_.emit(b, k, lists.front(), "cw:kills", title);
    if (kills_pressed_) {
      if (const std::optional<core::ControlId> first = kills_table_.first_row()) focus_row(*first);
      kills_pressed_ = false;
    }
  }

  // Tab from the realm with a full list open: the tabs, the next stop, are hidden under it, so Tab would pass them.
  bool before_tab(int step) override {
    if (step <= 0 || expanded_key_.empty() || expanded_stop_ != "realm") return false;
    place_focus(core::ControlId::structural(core::Key("cw:group:" + expanded_key_)));   // its rows go: not said
    collapse_view(expanded_key_);
    tabs_next_ = true;
    return true;
  }

  // The window closed: the game forgets its full lists, and so do these groups.
  void on_pop() override {
    ModelledScreen::on_pop();
    for (const char* k : {"modifiers", "titles", "claims", "diplomacy"}) open_.erase(k);
    expanded_key_.clear();
    closing_key_.clear();
    opened_at_ = 0;
    tabs_next_ = false;
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    renamed_ = false;
    surface_ = surface;
    frame_ = current_frame();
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

 private:
  // ---- rows ----

  core::NodeVtablePtr row(const game::Item& item, const std::string& label, const RowExtras& extras = {}) {
    return nodes_.node(surface_, item, label, extras);
  }
  game::Item item_of(Widget w) { return game::describe(w, game::path(surface_.widget, w)); }
  void add(core::GraphBuilder& b, const game::Item& item, const std::string& label, const RowExtras& extras = {}) {
    if (!label.empty()) b.add_item(ItemNodes::id(item, "cw:"), row(item, label, extras));
  }
  // A widget whose words are its tooltip's first line (an icon, a coat of arms): the widget itself, or the first
  // widget inside it that has a tooltip (a modifier's tooltip is on its icon, inside the grid's entry).
  void add_tip(core::GraphBuilder& b, Widget w) {
    std::vector<Widget> look{w};
    for (std::size_t i = 0; i < look.size() && i < 16; ++i) {
      if (!nodes_.tip_line(game::path(surface_.widget, look[i]), look[i], frame_).empty()) { w = look[i]; break; }
      for (Widget k : game::shown_children(look[i])) look.push_back(k);
    }
    game::Item item = item_of(w);
    const std::string first = nodes_.tip_line(item.key, w, frame_);
    RowExtras extras;
    extras.named_from = first;
    add(b, item, first, extras);
  }

  // A person: "name, age", how they relate to you, their opinion. The portrait's tooltip has the name and age on its
  // first line and the relation on its second; the opinion is a number printed near the portrait.
  void add_person(core::GraphBuilder& b, Widget portrait, Widget around, const std::string& caption = {},
                  Widget opinion_elsewhere = nullptr) {
    game::Item item = item_of(portrait);
    item.kind = game::Kind::Button;
    item.button = true;
    // Some portraits' tooltips start with the opinion ("+100", then the name): the name is the first other line. The
    // personality ("Balanced", the cooltip's `AI_personality`) is not a relation: one with no relation to
    // read (a stranger's grandfather) has it second.
    std::vector<std::string> lines;
    for (const core::TextLine& l : nodes_.tip_text_lines(item.key, portrait, frame_)) {
      if (is_opinion(l.text)) continue;
      bool personality = false;
      for (const std::string& tag : l.tags)
        if (tag == "ck3access_personality") personality = true;   // game/gui.cpp, collect_texts
      if (personality) break;   // the relation, when there is one, comes before it
      lines.push_back(l.text);
    }
    if (lines.empty()) return;
    // The opinion printed by this portrait: in the largest box around it that holds no other portrait (a box that
    // holds several people holds their opinions too).
    Widget own = portrait;
    for (Widget p = game::parent(portrait); p && p != around; p = game::parent(p)) {
      std::vector<Widget> people;
      portraits_under(p, people);
      if (people.size() > 1) break;
      own = p;
    }
    if (around && own == portrait) own = around;
    std::string opinion;
    std::vector<Widget> texts;
    texts_under(own, texts);
    for (Widget t : texts) {
      const std::string s = game::speakable(game::raw_text(t));
      if (is_opinion(s)) { opinion = s; break; }
    }
    // The spouse's or co-ruler's opinion sits in a box of its own beside the portrait (`secondary_widget`).
    if (opinion.empty() && opinion_elsewhere) {
      std::vector<Widget> other;
      texts_under(opinion_elsewhere, other);
      for (Widget t : other)
        if (const std::string s = game::speakable(game::raw_text(t)); is_opinion(s)) { opinion = s; break; }
    }
    core::NodeVtablePtr vt = row(item, lines[0]);
    vt->announcements.pop_back();   // not the whole tooltip: Space reads it
    vt->announcements[0].live = false;
    const std::string relation = lines.size() > 1 ? lines[1] : std::string();
    if (!relation.empty()) vt->announcements.push_back(core::NodeAnnouncement{[relation] { return relation; }});
    if (!caption.empty() && relation.find(caption) == std::string::npos)
      vt->announcements.push_back(core::NodeAnnouncement{[caption] { return caption; }});
    if (!opinion.empty()) vt->announcements.push_back(core::NodeAnnouncement{[opinion] { return opinion; }});
    // The window's character's own opinion of their liege or host, under that portrait's caption (`liege_opinion`,
    // window_character.gui): read by its tooltip's first line, which says whose of whom, then the number.
    // Only the liege's or host's own portrait: the box nearest the opinion that holds a portrait holds this one alone.
    Widget liege_box = !caption.empty() && around ? game::find(around, "liege_opinion") : nullptr;
    if (liege_box) {
      std::vector<Widget> near;
      for (Widget p = game::parent(liege_box); p && near.empty(); p = game::parent(p)) portraits_under(p, near);
      if (!(near.size() == 1 && near.front() == portrait)) liege_box = nullptr;
    }
    if (liege_box)
      if (const Widget box = liege_box) {
        std::vector<Widget> more;
        texts_under(box, more);
        for (Widget t : more) {
          const std::string s = game::speakable(game::raw_text(t));
          if (!is_opinion(s)) continue;
          std::string said;
          for (Widget h = t; h && h != around && said.empty(); h = game::parent(h))
            said = nodes_.tip_line(game::path(surface_.widget, h), h, frame_);
          if (said.empty()) said = s;
          else {
            while (!said.empty() && (said.back() == ':' || said.back() == ' ')) said.pop_back();
            said += loc::current().punctuation().list + s;
          }
          vt->announcements.push_back(core::NodeAnnouncement{[said] { return said; }});
          break;
        }
      }
    // Dead: the skull beside the portrait, whose tooltip says how and when ("Died of old age on ...").
    if (const Widget dead = game::find(own, "is_dead")) {
      const std::string how = nodes_.tip_line(game::path(surface_.widget, dead), dead, frame_);
      if (!how.empty()) vt->announcements.push_back(core::NodeAnnouncement{[how] { return how; }});
    }
    b.add_item(ItemNodes::id(item, "cw:"), vt);
  }

  // A closed group of things the window shows as icons ("Traits, 6"), each read by its tooltip's first line.
  void add_icon_group(core::GraphBuilder& b, const std::string& key, const std::string& title,
                      const std::vector<Widget>& icons) {
    if (icons.empty()) return;
    const std::string label = title + loc::current().punctuation().list + std::to_string(icons.size());
    auto header = controls::group([label] { return label; });
    header->on_expand = [this, key] { open_.insert(key); };
    header->on_collapse = [this, key] { open_.erase(key); };
    b.begin_group(core::ControlId::structural(core::Key("cw:group:" + key)), header, open_.count(key) != 0);
    for (Widget w : icons) add_tip(b, w);
    b.end_group();
  }

  // ---- Character ----

  void character_stop(core::GraphBuilder& b, Widget window, Widget main, Widget info) {
    b.begin_stop("character");
    // The character: the main portrait, named by the name and age above the traits; how they relate to you after.
    const Widget name = game::find(info, "character_name");
    const Widget age = game::find(info, "character_age");
    const Widget relation = game::find(info, "character_relation_to_you");
    std::vector<Widget> portraits;
    portraits_under(game::find(main, "tutorial_highlight_main_character_button"), portraits);
    if (!portraits.empty() && name) {
      game::Item item = item_of(portraits.front());
      item.kind = game::Kind::Button;
      item.button = true;
      std::string said = game::speakable(game::raw_text(name));
      while (!said.empty() && (said.back() == ',' || said.back() == ' ')) said.pop_back();
      if (age) said += loc::current().punctuation().list + game::speakable(game::raw_text(age));
      core::NodeVtablePtr vt = row(item, said);
      vt->announcements.pop_back();
      if (relation) {
        const std::string r = game::speakable(game::raw_text(relation));
        vt->announcements.push_back(core::NodeAnnouncement{[r] { return r; }});
      }
      // Dead: after the age the window has two icons in a box (hbox_character_view_name_age_health): the health of the
      // living, then the death's (visible while IsDeadAndValid), whose tooltip says how and when.
      if (age)
        for (Widget k : game::shown_children(game::parent(age))) {
          if (game::is_text(k)) continue;
          const std::vector<Widget> icons = game::children(k);
          if (icons.size() == 2 && game::class_name(icons[1]) == "CPdxGuiIcon" && !game::hidden(icons[1])) {
            const std::string how = nodes_.tip_line(game::path(surface_.widget, icons[1]), icons[1], frame_);
            if (!how.empty()) vt->announcements.push_back(core::NodeAnnouncement{[how] { return how; }});
          }
        }
      b.add_item(ItemNodes::id(item, "cw:"), vt);
      main_id_ = ItemNodes::id(item, "cw:");
      shown_ = said;
      // Another character in the same window: focus goes to their name in this very render (a pending request), so
      // the rows that went with the last one (an open group's, a diplomacy entry pressed) are not read on the way.
      renamed_ = !said_.empty() && shown_ != said_;
      if (renamed_) {
        focus_row(*main_id_);
        said_ = shown_;
      }
    }
    // The people around them: every other portrait at the top (spouse, heir, liege, superior, host...), and the
    // empty spouse slot ("Find Spouse").
    for (std::size_t i = 1; i < portraits.size(); ++i) add_person(b, portraits[i], game::parent(portraits[i]));
    std::vector<Widget> others;
    portraits_under(main, others);
    // The box beside the spouse's or co-ruler's portrait with their opinion and what they are ("Co-Emperor"): a child
    // of the main area with no portrait in it (window_character.gui, `secondary_widget`).
    Widget secondary = nullptr;
    for (Widget k : game::shown_children(main)) {
      std::vector<Widget> in;
      portraits_under(k, in);
      std::vector<Widget> texts;
      texts_under(k, texts);
      if (in.empty() && !texts.empty()) { secondary = k; break; }
    }
    if (const Widget top = game::find(window, "main_content")) {
      for (Widget k : game::shown_children(top))
        if (k != main && k != info && game::find(k, "liege_etc_area")) portraits_under(k, others);
    }
    for (Widget w : others) {
      if (std::find(portraits.begin(), portraits.end(), w) != portraits.end()) continue;
      // The portrait's caption ("Host", "Liege", "Player Heir"): the first words in the nearest box around it that
      // has any besides an opinion.
      std::string caption;
      Widget around = game::parent(w);
      for (int up = 0; up < 4 && around && caption.empty(); ++up, around = game::parent(around)) {
        std::vector<Widget> texts;
        texts_under(around, texts);
        for (Widget t : texts) {
          const std::string said = game::speakable(game::raw_text(t));
          if (!said.empty() && !is_opinion(said)) { caption = said; break; }
        }
        if (!caption.empty()) break;
      }
      add_person(b, w, around ? around : game::parent(w), caption, game::is_under(w, main) ? secondary : nullptr);
    }
    if (const Widget find_spouse = game::find(main, "marry_off_button")) {
      game::Item item = item_of(find_spouse);
      add(b, item, nodes_.label(item, frame_));
    }
    // Traits: every trait icon shown, in the window's order.
    std::vector<Widget> traits;
    if (const Widget box = game::find(info, "tutorial_highlight_traits"))
      collect_named(box, "trait_icon", traits, true);
    add_icon_group(b, "traits", game::speakable(game::localize("game_concept_traits")), traits);
    // Skills on one row: each skill's name (its icon's tooltip, up to a colon) and number.
    skills_row(b, info);
    // Faith and culture: the buttons beside the faith's icon.
    if (const Widget fc = game::find(info, "faith_and_culture")) {
      std::vector<game::Item> items = game::items(fc);
      for (std::size_t i = 0; i < items.size(); ++i) {
        game::Item& it = items[i];
        it.key = game::path(surface_.widget, it.widget);
        if (!it.button || it.label.empty()) continue;   // the faith icon repeats the faith's button
        add(b, it, nodes_.label(items, i, frame_));
      }
    }
    // The house: its coat of arms, whose tooltip is on the button group around the frame.
    if (Widget house = game::find(window, "house_frame")) {
      for (Widget p = game::parent(house); p && p != window; p = game::parent(p))
        if (game::class_name(p) == "CPdxGuiButtonGroup") { house = p; break; }
      add_tip(b, house);
    }
    // Modifiers: the small icons beside the skills, four at most, and "+N" for the rest; the button around them opens
    // the full list in the window's lower half.
    std::vector<Widget> modifiers;
    Widget modifiers_toggle = nullptr;
    if (const Widget grid = game::find(info, "modifiers_grid")) {
      for (Widget k : game::shown_children(grid)) {
        std::vector<Widget> icons;
        collect_class(k, "CPdxGuiIcon", icons);
        if (!icons.empty()) modifiers.push_back(k);
      }
      for (Widget p = game::parent(grid); p && p != info; p = game::parent(p))
        if (game::class_name(p) == "CPdxGuiButtonGroup") { modifiers_toggle = p; break; }
    }
    expandable_group(b, "character", "modifiers", game::speakable(game::localize("game_concept_modifiers")), modifiers,
                     modifiers_toggle, game::find(window, "modifiers_expanded"), true);
  }

  static void collect_named(Widget w, std::string_view name, std::vector<Widget>& out, bool parent_of = false,
                            int depth = 0) {
    if (depth > 20 || game::hidden(w)) return;
    if (game::name(w) == name) { out.push_back(parent_of ? game::parent(w) : w); return; }
    for (Widget k : game::children(w)) collect_named(k, name, out, parent_of, depth + 1);
  }
  static void collect_class(Widget w, std::string_view cls, std::vector<Widget>& out, int depth = 0) {
    if (depth > 20 || game::hidden(w)) return;
    if (game::class_name(w) == cls) out.push_back(w);
    for (Widget k : game::children(w)) collect_class(k, cls, out, depth + 1);
  }

  void skills_row(core::GraphBuilder& b, Widget info) {
    const Widget box = game::find(info, "skills_culture_religion");
    if (!box) return;
    // Each skill is a box of an icon (named *_icon) and a number.
    std::vector<std::pair<Widget, Widget>> skills;   // icon, number
    std::function<void(Widget, int)> walk = [&](Widget w, int depth) {
      if (depth > 12 || game::hidden(w) || w == game::find(info, "faith_and_culture")) return;
      Widget icon = nullptr, value = nullptr;
      for (Widget k : game::shown_children(w)) {
        const std::string n = game::name(k);
        if (!icon && n.size() > 5 && n.compare(n.size() - 5, 5, "_icon") == 0) icon = k;
        if (!value && game::is_text(k)) value = k;
      }
      if (icon && value) { skills.push_back({icon, value}); return; }
      for (Widget k : game::shown_children(w)) walk(k, depth + 1);
    };
    walk(box, 0);
    if (skills.empty()) return;
    std::vector<std::string> names;
    for (std::size_t i = 0; i < skills.size(); ++i) {
      // the tooltip is on the box of the icon and the number
      std::string n = nodes_.tip_line("cw:skill:" + std::to_string(i), game::parent(skills[i].first), frame_);
      const std::size_t colon = n.find(':');
      if (colon != std::string::npos) n = n.substr(0, colon);
      names.push_back(n);
    }
    core::MessageBuilder m;
    for (std::size_t i = 0; i < skills.size(); ++i)
      m.list_item().fragment(names[i] + " " + game::speakable(game::raw_text(skills[i].second)));
    const std::string said = m.build();
    core::Screen* screen = this;
    std::vector<std::pair<std::string, Widget>> tips;
    for (std::size_t i = 0; i < skills.size(); ++i) tips.push_back({names[i], game::parent(skills[i].first)});
    auto vt = controls::text([said] { return said; }, [screen, tips] {
      std::vector<core::TooltipLink> links;
      for (const auto& [n, w] : tips) links.push_back(ItemNodes::tooltip_link(n, w));
      core::TooltipScreen::follow(*screen, nullptr, std::move(links));
    });
    b.add_item(core::ControlId::structural(core::Key("cw:skills")), vt);
  }

  // ---- Realm ----

  void realm_stop(core::GraphBuilder& b, Widget window) {
    const Widget realm = game::find(window, "realm_info");
    if (!realm) return;
    b.begin_stop("realm");
    b.push_context(game::speakable(game::localize("game_concept_realm")));
    if (const Widget stats = game::find(realm, "character_view_secondary_stats_bar"))
      for (Widget k : game::shown_children(stats)) resource_row(b, k);
    // No realm (a courtier, the dead): in its place the window says "Unlanded" and where they are ("In Thomond").
    const Widget shield_box = game::find(realm, "realm_shield");   // a box, and the button in it (hidden without a realm)
    const Widget shield_button = !shield_box ? nullptr
                                 : game::is_button(shield_box) ? shield_box
                                 : game::first_where(shield_box, [](Widget w) { return game::is_button(w); });
    if (!shield_button) {
      core::MessageBuilder m;
      Widget first = nullptr;
      for (const char* n : {"character_title", "government_type"})
        if (const Widget t = game::find(realm, n); t && game::is_text(t)) {
          const std::string str = game::speakable(game::raw_text(t));
          if (str.empty()) continue;
          // "In" a place: the place is a link; the dead are in none, and their "In" is left out.
          if (std::string_view(n) == "government_type" && core::clean_game_text(game::raw_text(t)).links.empty()) continue;
          if (!first) first = t;
          m.list_item().fragment(str);
        }
      if (first) add(b, item_of(first), m.build());
    }
    // The primary title: its coat of arms, named by the title and the government beside it.
    if (const Widget shield = game::find(realm, "realm_shield")) {
      const Widget button = game::is_button(shield) ? shield : game::first_where(shield, [](Widget w) { return game::is_button(w); });
      if (button) {
        game::Item item = item_of(button);
        core::MessageBuilder m;
        if (const Widget t = game::find(realm, "character_title")) m.list_item().fragment(game::speakable(game::raw_text(t)));
        if (const Widget g = game::find(realm, "government_type")) m.list_item().fragment(game::speakable(game::raw_text(g)));
        add(b, item, m.build());
      }
      if (const Widget domain = game::find(realm, "domain_limit")) {
        const Widget icon = game::find(realm, "domain_icon");
        const Widget box = icon ? game::parent(icon) : nullptr;
        const std::string name = box ? nodes_.tip_line("cw:domain", box, frame_) : std::string();
        game::Item item = item_of(domain);
        RowExtras extras;
        extras.tooltip_from = box;
        add(b, item, (name.empty() ? std::string() : name.substr(0, name.find(':')) + loc::current().punctuation().list) +
                         game::speakable(game::raw_text(domain)), extras);
      }
    }
    // A realm with a treasury of its own (the Papacy, an administrative realm): its gold, beside the domain.
    if (const Widget icon = game::find(realm, "treasury_icon"))
      if (const Widget box = game::parent(icon)) {
        resource_row(b, box);
        // Beside it, a trading realm's: its company's size, the highest category of its trade goods, its profit
        // routes (each a box with a number, named by its tooltip).
        bool after = false;
        if (const Widget row = game::parent(box))
          for (Widget k : game::shown_children(row)) {
            if (k == box) { after = true; continue; }
            if (!after) continue;
            for (Widget g : game::shown_children(k)) {
              std::vector<Widget> texts;
              texts_under(g, texts);
              if (!texts.empty()) resource_row(b, g);
            }
          }
      }
    // A trading realm's trade posts ("1/4").
    if (const Widget icon = game::find(realm, "trade_post_icon"))
      if (const Widget box = game::parent(icon)) resource_row(b, box);
    // Titles and claims: their coats of arms, each named by its tooltip.
    titles_group(b, window, game::find(realm, "char_view_titles"), "titles", "coa_title_frame");
    titles_group(b, window, game::find(realm, "claims"), "claims", "claim");
    diplomacy_group(b, window, realm);
    b.pop_context();
  }

  // A resource of the bar under the character (gold, prestige, piety, legitimacy, soldiers...): named by its icon's
  // game concept (`icon_gold`: "Gold"), else by its tooltip's first line up to a colon; the number after. The
  // tooltip sits on the box around the icon and the number (`hbox = { tooltip = ... }`).
  void resource_row(core::GraphBuilder& b, Widget entry) {
    std::vector<Widget> texts;
    texts_under(entry, texts);
    if (texts.empty()) return;
    Widget holder = nullptr;
    std::vector<Widget> look{entry};
    for (std::size_t i = 0; i < look.size() && i < 12 && !holder; ++i) {
      if (!nodes_.tip_line(game::path(surface_.widget, look[i]), look[i], frame_).empty()) holder = look[i];
      for (Widget k : game::shown_children(look[i])) look.push_back(k);
    }
    std::string name;
    if (const Widget icon = game::first_where(entry, [](Widget w) { return game::class_name(w) == "CPdxGuiIcon" && !game::name(w).empty(); })) {
      std::string n = game::name(icon);
      for (const char* cut : {"icon_", "_icon"}) {
        const std::size_t at = n.find(cut);
        if (at != std::string::npos) n.erase(at, 5);
      }
      name = game::speakable(game::localize("game_concept_" + n));
    }
    const std::string first = holder ? nodes_.tip_line(game::path(surface_.widget, holder), holder, frame_) : std::string();
    if (name.empty()) name = first.substr(0, first.find(':'));
    core::MessageBuilder m;
    m.list_item().fragment(name);
    for (Widget t : texts) m.list_item().fragment(game::speakable(game::raw_text(t)));
    game::Item item = item_of(holder ? holder : texts.front());
    item.kind = game::is_button(item.widget) ? game::Kind::Button : game::Kind::Text;
    RowExtras extras;
    extras.named_from = first;
    add(b, item, m.build(), extras);
  }

  // "3 Titles" or "1 Claim": its count text names the group; each coat of arms is a row.
  void titles_group(core::GraphBuilder& b, Widget window, Widget box, const std::string& key, std::string_view coat) {
    if (!box) return;
    std::vector<Widget> coats;
    collect_named(box, coat, coats);
    if (coats.empty()) return;
    std::vector<Widget> texts;
    texts_under(box, texts);
    std::string title;
    for (Widget t : texts) {
      const std::string s = game::speakable(game::raw_text(t));
      if (!s.empty() && s[0] != '+') { title = s; break; }
    }
    // A coat of arms is an entry of a grid; the entry, or something in it, has the tooltip that names the title (a
    // claim's is on the entry itself, the coat inside it has its tooltip turned off).
    std::vector<Widget> entries;
    for (Widget w : coats) {
      Widget entry = w;
      for (Widget p = w; p && p != box; p = game::parent(p)) {
        const Widget up = game::parent(p);
        if (up && game::is_grid(up)) { entry = p; break; }
      }
      entries.push_back(entry);
    }
    // The "+" button beside the heading ("+3" when there are more than the eight shown) opens the full list.
    Widget toggle = nullptr;
    for (Widget t : texts)
      if (game::speakable(game::raw_text(t)).rfind('+', 0) == 0) {
        for (Widget p = game::parent(t); p && p != box && !toggle; p = game::parent(p))
          if (game::is_button(p)) toggle = p;
        if (toggle) break;
      }
    expandable_group(b, "realm", key, title, entries, toggle, game::find(window, key + "_expanded"), false);
  }

  // ---- Groups whose full list is the game's own view ----
  // The window shows only so many modifiers (4), titles and claims (8); "+N" on the button beside them is how many
  // more, and the button opens the full list in the window's lower half in place of the tabs (`*_expanded`, the
  // one place it has for that: relations' Show all, traits, titles, claims, diplomacy, modifiers). Opening such a
  // group opens that view for the player, and the group reads every entry from it; closing the group, or leaving
  // its Tab-stop, closes the view again (the user, 2026-11-20: "when you expand show all").

  // Diplomacy: wars, alliances, truces, confederations. The window shows four, as coats of arms named by their
  // tooltips, and no count of the rest; its heading's button opens the full list (and, the game's choice, the
  // diplomatic map mode; closing it sets the realms map mode: accepted, the user, 2026-11-20). A group like Titles:
  // opened, it reads the full list, each entry its words with the war score, when there is one.
  void diplomacy_group(core::GraphBuilder& b, Widget window, Widget realm) {
    const Widget box = game::find(realm, "diplomacy");
    const Widget grid = box ? game::find(box, "diplomacy_items") : nullptr;
    if (!grid) return;
    std::vector<Widget> entries;
    for (Widget e : game::shown_children(grid)) entries.push_back(e);
    const Widget toggle = toggle_widget(window, "diplomacy");
    std::string title;
    if (toggle) {
      std::vector<Widget> texts;
      texts_under(toggle, texts);
      for (Widget t : texts)
        if (const std::string str = game::speakable(game::raw_text(t)); !str.empty()) { title = str; break; }
    }
    if (title.empty()) title = game::speakable(game::localize("CV_DIPLOMACY"));
    // Some realms show how many more there are ("+23" by the heading: a nomad's): then the count is said.
    if (const int more = extras_on(toggle); more > 0)
      title += loc::current().punctuation().list + std::to_string(entries.size() + static_cast<std::size_t>(more));
    expandable_group(b, "realm", "diplomacy", title, entries, toggle, game::find(window, "diplomacy_expanded"), false, true);
  }

  // One entry of the full diplomacy list: its button group (the click opens the war, the alliance...), named by the
  // first line of its words ("Attacking Basileus Konstantinos X in the Seljuk Invasion of Armenia", "Allied to Khan
  // Ibrahim II of Transoxiana"); the rest of the words, the war score among them, is the entry's tooltip, read after.
  void add_diplomacy_entry(core::GraphBuilder& b, Widget entry) {
    const Widget group = game::first_where(entry, [](Widget w) { return game::class_name(w) == "CPdxGuiButtonGroup"; });
    if (!group) { add_entry(b, entry, false); return; }
    std::string first;
    std::vector<Widget> texts;
    texts_under(group, texts);
    for (Widget t : texts) {
      if (game::name(t) == "warscore") continue;   // the tooltip says it, with its name
      const core::GameText text = core::clean_game_text(game::raw_text(t));
      if (!text.lines.empty()) { first = game::speakable(text.lines.front().text); break; }
    }
    if (first.empty()) { add_tip(b, group); return; }
    game::Item item = item_of(group);
    item.kind = game::Kind::Button;
    item.button = true;
    RowExtras extras;
    extras.named_from = first;
    add(b, item, first, extras);
  }

  // The "+N" on the button: how many are not shown; 0 when it is not shown.
  static int extras_on(Widget toggle) {
    if (!toggle) return 0;
    std::vector<Widget> texts;
    texts_under(toggle, texts);
    for (Widget t : texts) {
      const std::string s = game::speakable(game::raw_text(t));
      if (s.size() > 1 && s[0] == '+' && std::isdigit(static_cast<unsigned char>(s[1]))) return std::atoi(s.c_str() + 1);
    }
    return 0;
  }
  static bool view_shown(Widget view) { return view && !game::hidden(view); }

  // The view's entries. Every full list is laid out alike: its heading (a text) above the box of its data model; the
  // entries are that box's children, however few. A view not laid out so: the children of the widget in it with the
  // most shown children.
  static std::vector<Widget> view_entries(Widget view) {
    std::vector<Widget> look{view};
    for (std::size_t i = 0; i < look.size() && i < 200; ++i) {
      const std::vector<Widget> kids = game::shown_children(look[i]);
      Widget box = nullptr;
      int boxes = 0;
      bool heading = false;
      for (Widget k : kids) {
        if (game::is_text(k)) heading = true;
        else if (!game::shown_children(k).empty()) { box = k; ++boxes; }   // spacers hold nothing
      }
      if (heading && boxes == 1) return game::shown_children(box);
      for (Widget k : kids) look.push_back(k);
    }
    std::vector<Widget> best;
    std::vector<std::pair<Widget, int>> deep{{view, 0}};
    for (std::size_t i = 0; i < deep.size() && i < 400; ++i) {
      std::vector<Widget> kids = game::shown_children(deep[i].first);
      if (kids.size() > best.size()) best = kids;
      if (deep[i].second < 12)
        for (Widget k : kids) deep.emplace_back(k, deep[i].second + 1);
    }
    return best;
  }

  void expandable_group(core::GraphBuilder& b, const std::string& stop, const std::string& key, const std::string& title,
                        const std::vector<Widget>& shown, Widget toggle, Widget view, bool count_in_label,
                        bool always_view = false) {
    if (shown.empty() || title.empty()) return;
    // Diplomacy says no count of the rest: its full list is opened every time (it is the one with each entry's words).
    const int extras = always_view ? 1 : extras_on(toggle);
    const bool expanded = view_shown(view);
    // The view the mod opened was taken by another (the player opened Show all elsewhere): the group closes.
    if (expanded_key_ == key && !expanded && opened_at_ && game::frame_passed_since(opened_at_) && other_view_shown()) {
      expanded_key_.clear();
      open_.erase(key);
    }
    // Shown and not opened by the mod (the window was left with it open, or the core restarted): the group's own, as
    // if opened here, so leaving its Tab-stop closes it.
    if (!expanded && closing_key_ == key) closing_key_.clear();   // the game has closed it
    if (expanded && expanded_key_.empty() && closing_key_ != key) {
      expanded_key_ = key;
      expanded_stop_ = stop;
      open_.insert(key);
    }
    const std::string label = count_in_label && !always_view ? title + loc::current().punctuation().list +
                                                   std::to_string(shown.size() + static_cast<std::size_t>(extras))
                                             : title;
    auto header = controls::group([label] { return label; });
    header->on_expand = [this, key, stop, extras, has_toggle = toggle != nullptr] {
      open_.insert(key);
      if (extras > 0 && has_toggle) open_view(key, stop);
    };
    header->on_collapse = [this, key] { open_.erase(key); collapse_view(key); };
    b.begin_group(core::ControlId::structural(core::Key("cw:group:" + key)), header, open_.count(key) != 0);
    if (expanded && expanded_key_ == key) {
      for (Widget e : view_entries(view)) {
        if (key == "diplomacy") add_diplomacy_entry(b, e);
        else add_entry(b, e, count_in_label);
      }
    } else {
      for (Widget w : shown) add_tip(b, w);
    }
    b.end_group();
  }

  // An entry of a full list: a title's or a claim's by its tooltip's first line, as when the group is not opened; a
  // modifier's by its texts (its name, then its description, its stacks), the tooltip of what has one (the stacks)
  // under Space.
  void add_entry(core::GraphBuilder& b, Widget entry, bool by_text) {
    std::vector<Widget> look{entry};
    Widget tip = nullptr;
    for (std::size_t i = 0; i < look.size() && i < 32 && !tip; ++i) {
      if (!nodes_.tip_line(game::path(surface_.widget, look[i]), look[i], frame_).empty()) tip = look[i];
      for (Widget k : game::shown_children(look[i])) look.push_back(k);
    }
    if (tip && !by_text) { add_tip(b, entry); return; }
    std::vector<Widget> texts;
    texts_under(entry, texts);
    Widget first = nullptr;
    std::string label;
    core::MessageBuilder rest;
    for (Widget t : texts) {
      const std::string s = game::speakable(game::raw_text(t));
      if (s.empty()) continue;
      if (!first) { first = t; label = s; }
      else rest.list_item().fragment(s);
    }
    if (!first) return;
    RowExtras extras;
    extras.description = rest.build();
    extras.tooltip_from = tip;
    add(b, item_of(first), label, extras);
  }

  bool other_view_shown() const {
    const Widget window = surface_.widget;
    if (!window || !game::is_widget(window)) return false;
    for (const char* n : {"traits_expanded", "titles_expanded", "claims_expanded", "diplomacy_expanded", "modifiers_expanded"})
      if (n != expanded_key_ + "_expanded" && view_shown(game::find(window, n))) return true;
    return false;
  }

  // CALLS THE ENGINE (the button's own click): opens the group's full list.
  void open_view(const std::string& key, const std::string& stop) {
    const Widget window = surface_.widget;
    if (!window || !game::is_widget(window)) return;
    const Widget toggle = toggle_widget(window, key);
    if (!toggle || !game::is_button(toggle) || game::disabled(toggle)) return;
    if (view_shown(game::find(window, key + "_expanded"))) { expanded_key_ = key; expanded_stop_ = stop; return; }
    game::click(toggle);
    expanded_key_ = key;
    expanded_stop_ = stop;
    opened_at_ = game::frame_counter();
  }
  // CALLS THE ENGINE: closes it again, when the mod opened it and it still shows.
  void collapse_view(const std::string& key) {
    if (expanded_key_ != key) return;
    const std::string k = expanded_key_;
    expanded_key_.clear();
    opened_at_ = 0;
    open_.erase(k);
    const Widget window = surface_.widget;
    if (!window || !game::is_widget(window)) return;
    if (!view_shown(game::find(window, k + "_expanded"))) return;
    const Widget toggle = toggle_widget(window, k);
    if (toggle && game::is_button(toggle) && !game::disabled(toggle)) {
      game::click(toggle);
      closing_key_ = k;   // until the game hides it, it is not taken for one left open
    }
  }
  // The button that opens and closes the group's view, found again.
  static Widget toggle_widget(Widget window, const std::string& key) {
    if (key == "modifiers") {
      const Widget grid = game::find(window, "modifiers_grid");
      for (Widget p = grid ? game::parent(grid) : nullptr; p && p != window; p = game::parent(p))
        if (game::class_name(p) == "CPdxGuiButtonGroup") return p;
      return nullptr;
    }
    if (key == "diplomacy") {   // the heading's button, the first in the box (the entries' coats come after)
      const Widget box = game::find(window, "diplomacy");
      return box ? game::first_where(box, [](Widget w) { return game::is_button(w); }) : nullptr;
    }
    const Widget box = game::find(window, key == "titles" ? "char_view_titles" : "claims");
    if (!box) return nullptr;
    std::vector<Widget> texts;
    texts_under(box, texts);
    for (Widget t : texts)
      if (game::speakable(game::raw_text(t)).rfind('+', 0) == 0)
        for (Widget p = game::parent(t); p && p != box; p = game::parent(p))
          if (game::is_button(p)) return p;
    return nullptr;
  }

  // ---- The tabs ----

  void tabs_stop(core::GraphBuilder& b, Widget window) {
    // Hidden while a full list (Modifiers, Titles, Claims; a relation's Show all) shows in their place.
    const Widget tabs = game::find(window, "tabs");
    if (!tabs) return;
    b.begin_stop("tabs");
    b.start_row(core::Key("cw:tabs"));
    std::string chosen;
    for (Widget t : game::shown_children(tabs)) {
      if (!game::is_button(t)) continue;
      game::Item item = item_of(t);
      item.selected = game::pressed_in(t);
      if (item.selected.value_or(false)) chosen = item.label;
      add(b, item, item.label);
    }
    b.end_row();
    // The chosen tab's content: the shown sibling after the tab row that holds anything.
    const Widget content = game::parent(tabs);
    bool after = false;
    for (Widget k : game::shown_children(content)) {
      if (k == tabs) { after = true; continue; }
      if (!after) continue;
      const std::vector<CharacterTable::Found> lists = CharacterTable::find(k);
      if (!lists.empty()) {
        table_.emit(b, surface_, lists.front(), "cw:list", chosen);
        continue;
      }
      people(b, k);
    }
  }

  // A tab of people under headings (Family, Relationships): each heading a context and a region, each portrait a
  // person, an empty slot's button once per heading ("Find Spouse"), a "show all" button as it is.
  void people(core::GraphBuilder& b, Widget tab) {
    // A group of more people than it shows (Friends with "+2", Children past 7) has a button over its heading that
    // swaps the whole tab for that group alone, all of it, with the same button to go back. The mod does not press it
    // for the player (the tab's other groups would vanish meanwhile): it is the group's last row, "Show all, 9", or
    // "Back" in the group's own view (its widget is named *_expanded).
    const bool expanded = game::first_where(tab, [](Widget w) {
      const std::string n = game::name(w);
      return n.size() > 9 && n.compare(n.size() - 9, 9, "_expanded") == 0;
    }) != nullptr;
    std::vector<game::Item> items = game::items(tab);
    bool in_group = false;
    std::unordered_set<std::string> slots;   // empty-slot buttons already read under this heading
    std::optional<game::Item> show_all;      // the current group's button, read after its people
    std::optional<game::Item> pending;       // a button seen before its group's heading
    Widget heading_box = nullptr;            // the box of the heading's text, where "+2" (how many more) sits
    int shown = 0, more = 0;
    std::optional<core::ControlId> land;   // where focus goes when the view has just swapped
    std::string heading;
    auto finish_group = [&] {
      if (show_all) {
        std::string label;
        if (expanded) label = game::speakable(game::localize("BACK_LABEL"));
        else label = game::speakable(game::localize("MARKET_WINDOW_SHOW_ALL_GOODS")) + loc::current().punctuation().list +
                     std::to_string(shown + more);
        show_all->selected.reset();
        add(b, *show_all, label);
        if (!expanded && heading == expanded_heading_) land = ItemNodes::id(*show_all, "cw:");
        if (expanded) expanded_heading_ = heading;
      }
      show_all.reset();
      shown = more = 0;
      if (in_group) b.pop_context();
      in_group = false;
    };
    for (std::size_t i = 0; i < items.size(); ++i) {
      game::Item& item = items[i];
      item.key = game::path(surface_.widget, item.widget);
      if (item.kind == game::Kind::Text) {
        if (is_opinion(item.label)) {   // a portrait's opinion is read with the person; "+2" by a heading is more
          if (heading_box && game::parent(item.widget) == heading_box) more = std::atoi(item.label.c_str() + 1);
          continue;
        }
        // a heading: the group before it ends here, unless its button (which comes before the heading) ended it
        if (!pending) finish_group();
        show_all = pending;
        pending.reset();
        heading_box = game::parent(item.widget);
        heading = item.label;
        b.set_region(core::Key("cw:heading:" + item.key));
        b.push_context(item.label);
        in_group = true;
        slots.clear();
        continue;
      }
      if (is_portrait(item.widget)) {
        // An empty slot is a portrait too, whose tooltip says what clicking it does ("Find Spouse"): read once
        // under its heading. People have names of their own.
        std::string first;
        for (const std::string& l : nodes_.tip_lines(item.key, item.widget, frame_))
          if (!is_opinion(l)) { first = l; break; }
        if (!first.empty() && !slots.insert(first).second) continue;
        add_person(b, item.widget, game::parent(game::parent(item.widget)));
        if (expanded && shown == 0 && !land) land = ItemNodes::id(item, "cw:");
        ++shown;
        continue;
      }
      if (!item.button) continue;
      // A button beside one person's portrait (their title's coat of arms on the picture) is part of that person,
      // whose name already says the title ("King Brian mac Cennetig of Ireland"): not a person of the group.
      bool beside_portrait = false;
      Widget up = game::parent(item.widget);
      for (int depth = 0; depth < 4 && up && !beside_portrait; ++depth, up = game::parent(up)) {
        std::vector<Widget> people;
        portraits_under(up, people);
        if (people.size() > 1) break;
        beside_portrait = people.size() == 1;
      }
      if (beside_portrait) continue;
      std::string label = nodes_.label(item, frame_);
      if (label.empty()) {
        // The button over a heading (its parent also holds the heading's text): the group's show-all, read last.
        const Widget parent = game::parent(item.widget);
        if (parent && game::first_where(parent, [&item](Widget w) { return w != item.widget && game::is_text(w) && !game::is_under(w, item.widget); })) {
          finish_group();
          pending = item;
        }
        continue;
      }
      if (!slots.insert(label).second) continue;   // one "Find Spouse" per heading
      add(b, item, label);
    }
    finish_group();
    b.set_region(core::Key());
    // The view swapped (Show all, or Back): focus to its first person, or back to the Show all that was pressed.
    if (expanded != was_expanded_ && land) focus_row(*land);   // a pending request: applied to this render
    was_expanded_ = expanded;
  }

  // ---- Actions ----

  void actions_stop(core::GraphBuilder& b, Widget window, Widget main) {
    b.begin_stop("actions");
    // The character's own buttons show only while the mouse is over the portrait (the portrait's state
    // `_mouse_hierarchy_enter` sets the variable that shows them, `_mouse_hierarchy_leave` clears it). The mod has no
    // mouse: it runs the enter state itself, CALLING THE ENGINE, once each time it finds them hidden, and the game then
    // shows them with each button's own conditions.
    const Widget portrait = game::find(main, "tutorial_highlight_main_character_button");
    const Widget own_any = game::find_any(main, "character_buttons");
    if (own_any && game::hidden(own_any)) {
      if (!revealing_ && portrait) revealing_ = game::trigger_state(portrait, "_mouse_hierarchy_enter");
    } else {
      revealing_ = false;
    }
    // The character's own buttons (customize, memories, lifestyle, inventory), the kill list, then the window's
    // (pin, back, me, close). The debug mode's buttons there have no names and are left out.
    std::vector<Widget> buttons;
    if (const Widget own = game::find(main, "character_buttons"))
      for (const game::Item& it : game::items(own)) if (it.button) buttons.push_back(it.widget);
    for (const char* n : {"open_kill_list", "open_royal_court", "button_pin", "button_back", "button_me", "button_close"})
      if (const Widget w = game::find(window, n)) buttons.push_back(game::is_button(w) ? w : game::first_where(w, [](Widget x) { return game::is_button(x); }));
    for (Widget w : buttons) {
      if (!w) continue;
      game::Item item = item_of(w);
      const std::string label = nodes_.label(item, frame_);
      // Customize, memories and lifestyle are a round frame with the button that does it inside (window_character.gui:
      // the outer `button_normal` has the tooltip, its last inner button the onclick); pressing the frame does
      // nothing. Inventory's frame is its button.
      const std::string n = game::name(w);
      if (n == "open_barbershop" || n == "open_memories" || n == "open_focus_button" || n == "open_kill_list") {
        Widget inner = nullptr;
        for (Widget k : game::shown_children(w))
          if (game::is_button(k)) inner = k;
        if (inner) {
          game::Item press = item_of(inner);
          press.kind = game::Kind::Button;
          press.button = true;
          press.disabled = game::disabled(inner);
          RowExtras extras;
          extras.tooltip_from = w;
          if (n == "open_kill_list") {
            // Pressed: the kill list opens as this window's last stop, and focus goes to its first character.
            core::NodeVtablePtr vt = row(press, label, extras);
            auto click = vt->on_activate;
            vt->on_activate = [this, click] {
              kills_pressed_ = true;
              if (click) click();
            };
            kills_button_ = ItemNodes::id(press, "cw:");
            if (!label.empty()) b.add_item(*kills_button_, vt);
            continue;
          }
          if (n == "open_memories") {
            // Pressed: the memories open as this window's last stop, and focus goes to the first of them.
            core::NodeVtablePtr vt = row(press, label, extras);
            auto click = vt->on_activate;
            vt->on_activate = [this, click] {
              memories_pressed_ = true;
              if (click) click();
            };
            memories_button_ = ItemNodes::id(press, "cw:");
            if (!label.empty()) b.add_item(*memories_button_, vt);
            continue;
          }
          add(b, press, label, extras);
          continue;
        }
      }
      add(b, item, label);
    }
  }

  ItemNodes nodes_{*this};
  CharacterTable table_{*this};
  std::unordered_set<std::string> open_;   // the groups opened (traits, modifiers, titles, claims)
  game::Surface surface_;
  int frame_ = 0;
  std::string shown_, said_;                  // the character shown in the last render, and the one focus went to
  std::optional<core::ControlId> main_id_;    // their row
  bool revealing_ = false;
  bool was_expanded_ = false;                 // the tab showed one group alone (Show all) in the last render
  std::string expanded_heading_;              // that group's heading
  std::string expanded_key_;                  // the group whose full list the mod opened (modifiers, titles, claims)
  std::string expanded_stop_;                 // its Tab-stop
  int opened_at_ = 0;                         // the game's frame when the mod pressed its button
  std::string closing_key_;                   // the group the mod closed, while the game still shows it
  bool tabs_next_ = false;
  MemoriesPart memories_{*this};
  CharacterTable kills_table_{*this};
  bool kills_shown_ = false, kills_pressed_ = false, in_kills_ = false, was_in_kills_ = false;
  std::optional<core::ControlId> kills_button_;
  bool memories_shown_ = false;               // the memories window showed in the last render
  bool renamed_ = false;                      // this render shows another character: focus goes to their name
  std::string memories_title_;                // whose memories they were then
  bool memories_pressed_ = false;             // the Memories button was pressed: focus goes to the first memory
  bool in_memories_ = false, was_in_memories_ = false;   // focus is (was, at the last render) in the memories
  std::optional<core::ControlId> memories_button_;                    // Tab was pressed in the realm with a list open: focus goes to the tabs
  std::optional<core::ControlId> landing_;    // a row focus moves to on the next update                    // the portrait's hover state has been run and the buttons not shown yet
};

}  // namespace

void register_character_window(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<CharacterWindowScreen>());
}

}  // namespace ck3::app
