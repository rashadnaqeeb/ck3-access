// The character window's character and realm stops (character_window.h).
#include <algorithm>
#include <functional>

#include "app/app.h"
#include "app/character_window.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/loc.h"
#include "core/message_builder.h"
#include "core/overlay_screens.h"
#include "game/views.h"

namespace ck3::app {

using game::Widget;
namespace controls = core::controls;

// ---- Character ----

void CharacterWindowScreen::character_stop(core::GraphBuilder& b, Widget window, Widget main, Widget info) {
  const int frame = rows_.frame();
  // Looked for in each portrait's box, where any one box may lack them (window_rows.cpp): the window as a whole has
  // them, hidden or shown (every snapshot: is_dead 23 to 26 times, liege_opinion twice, under main_characters).
  parts().expect(main, "is_dead");
  parts().expect(main, "liege_opinion");
  b.begin_stop("character");
  // The character: the main portrait, named by the name and age above the traits; how they relate to you after.
  const Widget name = part(info, "character_name");
  const Widget age = part(info, "character_age");
  const Widget relation = part(info, "character_relation_to_you");
  std::vector<Widget> portraits = game::portraits_under(part(main, "tutorial_highlight_main_character_button"));
  if (!portraits.empty() && name) {
    game::Item item = rows_.item_of(portraits.front());
    item.kind = game::Kind::Button;
    item.button = true;
    std::string said = game::speakable(game::raw_text(name));
    while (!said.empty() && (said.back() == ',' || said.back() == ' ')) said.pop_back();
    if (age) said += loc::current().punctuation().list + game::speakable(game::raw_text(age));
    core::NodeVtablePtr vt = rows_.row(item, said);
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
          const std::string how = rows_.nodes().tip_line(game::path(rows_.surface().widget, icons[1]), icons[1], frame);
          if (!how.empty()) vt->announcements.push_back(core::NodeAnnouncement{[how] { return how; }});
        }
      }
    b.add_item(rows_.id(item), vt);
    main_id_ = rows_.id(item);
    shown_ = said;
    // Another character in the same window: focus goes to their name in this very render (a pending request), so the
    // rows that went with the last one (an open group's, a diplomacy entry pressed) are not read on the way.
    renamed_ = !said_.empty() && shown_ != said_;
    if (renamed_) {
      focus_row(*main_id_);
      said_ = shown_;
    }
  }
  // The people around them: every other portrait at the top (spouse, heir, liege, superior, host...), and the empty
  // spouse slot ("Find Spouse").
  for (std::size_t i = 1; i < portraits.size(); ++i) rows_.add_person(b, portraits[i], game::parent(portraits[i]));
  std::vector<Widget> others = game::portraits_under(main);
  // The box beside the spouse's or co-ruler's portrait with their opinion and what they are ("Co-Emperor"): a child
  // of the main area with no portrait in it (window_character.gui, `secondary_widget`).
  Widget secondary = nullptr;
  for (Widget k : game::shown_children(main))
    if (game::portraits_under(k).empty() && !game::texts_under(k).empty()) { secondary = k; break; }
  if (const Widget top = part(window, "main_content")) {
    for (Widget k : game::shown_children(top))
      if (k != main && k != info && Parts::optional(k, "liege_etc_area"))   // a test: which box holds the liege
        for (Widget p : game::portraits_under(k)) others.push_back(p);
  }
  for (Widget w : others) {
    if (std::find(portraits.begin(), portraits.end(), w) != portraits.end()) continue;
    // The portrait's caption ("Host", "Liege", "Player Heir"): the first words in the nearest box around it that has
    // any besides an opinion.
    std::string caption;
    Widget around = game::parent(w);
    for (int up = 0; up < 4 && around && caption.empty(); ++up, around = game::parent(around)) {
      for (Widget t : game::texts_under(around)) {
        const std::string said = game::speakable(game::raw_text(t));
        if (!said.empty() && !core::is_opinion(said)) { caption = said; break; }
      }
      if (!caption.empty()) break;
    }
    rows_.add_person(b, w, around ? around : game::parent(w), caption, game::is_under(w, main) ? secondary : nullptr);
  }
  if (const Widget find_spouse = part(main, "marry_off_button")) {
    game::Item item = rows_.item_of(find_spouse);
    rows_.add(b, item, rows_.nodes().label(item, frame));
  }
  // Traits: every trait icon shown, in the window's order.
  std::vector<Widget> traits;
  if (const Widget box = part(info, "tutorial_highlight_traits"))
    for (Widget icon : game::named_under(box, "trait_icon")) traits.push_back(game::parent(icon));
  views_.icon_group(b, "traits", game::speakable(game::localize("game_concept_traits")), traits,
                    [] { return game::views::character_traits_expanded(); });
  // Skills on one row: each skill's name (its icon's tooltip, up to a colon) and number.
  skills_row(b, info);
  // Faith and culture: the buttons beside the faith's icon.
  if (const Widget fc = part(info, "faith_and_culture")) {
    std::vector<game::Item> items = game::items(fc);
    for (std::size_t i = 0; i < items.size(); ++i) {
      game::Item& it = items[i];
      it.key = game::path(rows_.surface().widget, it.widget);
      if (!it.button || it.label.empty()) {   // the faith icon repeats the faith's button
        if (it.button) b.note_reference(it.widget);
        continue;
      }
      rows_.add(b, it, rows_.nodes().label(items, i, frame));
    }
  }
  // The house: its coat of arms, whose tooltip is on the button group around the frame.
  if (Widget house = part(window, "house_frame")) {
    for (Widget p = game::parent(house); p && p != window; p = game::parent(p))
      if (game::class_name(p) == "CPdxGuiButtonGroup") { house = p; break; }
    rows_.add_tip(b, house);
  }
  // Modifiers: the small icons beside the skills, four at most, and "+N" for the rest; the button around them opens
  // the full list in the window's lower half.
  std::vector<Widget> modifiers;
  if (const Widget grid = part(info, "modifiers_grid"))
    for (Widget k : game::shown_children(grid))
      if (game::first_where(k, [](Widget w) { return game::class_name(w) == "CPdxGuiIcon"; })) modifiers.push_back(k);
  views_.group(b, "character", "modifiers", game::speakable(game::localize("game_concept_modifiers")), modifiers,
               toggle_of("modifiers"), view_of("modifiers"), true);
}

void CharacterWindowScreen::skills_row(core::GraphBuilder& b, Widget info) {
  const Widget box = part(info, "skills_culture_religion");
  if (!box) return;
  const Widget faith_and_culture = part(info, "faith_and_culture");
  // Each skill is a box of an icon (named *_icon) and a number.
  std::vector<std::pair<Widget, Widget>> skills;   // icon, number
  std::function<void(Widget, int)> walk = [&](Widget w, int depth) {
    if (depth > 12 || game::hidden(w) || w == faith_and_culture) return;
    Widget icon = nullptr, value = nullptr;
    for (Widget k : game::shown_children(w)) {
      const std::string n = game::name(k);
      if (!icon && n.size() > 5 && n.ends_with("_icon")) icon = k;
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
    std::string n = rows_.nodes().tip_line("cw:skill:" + std::to_string(i), game::parent(skills[i].first), rows_.frame());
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

void CharacterWindowScreen::realm_stop(core::GraphBuilder& b, Widget window) {
  const Widget realm = part(window, "realm_info");
  if (!realm) return;
  b.begin_stop("realm");
  b.push_context(game::speakable(game::localize("game_concept_realm")));
  if (const Widget stats = part(realm, "character_view_secondary_stats_bar"))
    for (Widget k : game::shown_children(stats)) rows_.add_resource(b, k);
  // No realm (a courtier, the dead): in its place the window says "Unlanded" and where they are ("In Thomond").
  const Widget shield_box = part(realm, "realm_shield");   // a box, and the button in it (hidden without a realm)
  const Widget shield_button = !shield_box ? nullptr
                               : game::is_button(shield_box) ? shield_box
                               : game::first_where(shield_box, [](Widget w) { return game::is_button(w); });
  const Widget title_text = part(realm, "character_title");
  const Widget government = part(realm, "government_type");
  if (!shield_button) {
    core::MessageBuilder m;
    Widget first = nullptr;
    for (const Widget t : {title_text, government}) {
      if (!t || !game::is_text(t)) continue;
      const std::string str = game::speakable(game::raw_text(t));
      if (str.empty()) continue;
      // "In" a place: the place is a link; the dead are in none, and their "In" is left out.
      if (t == government && core::clean_game_text(game::raw_text(t)).links.empty()) continue;
      if (!first) first = t;
      m.list_item().fragment(str);
    }
    if (first) rows_.add(b, rows_.item_of(first), m.build());
  }
  // The primary title: its coat of arms, named by the title and the government beside it.
  if (shield_box) {
    if (shield_button) {
      game::Item item = rows_.item_of(shield_button);
      core::MessageBuilder m;
      if (title_text) m.list_item().fragment(game::speakable(game::raw_text(title_text)));
      if (government) m.list_item().fragment(game::speakable(game::raw_text(government)));
      rows_.add(b, item, m.build());
    }
    if (const Widget domain = part(realm, "domain_limit")) {
      const Widget icon = part(realm, "domain_icon");
      const Widget box = icon ? game::parent(icon) : nullptr;
      const std::string name = box ? rows_.nodes().tip_line("cw:domain", box, rows_.frame()) : std::string();
      game::Item item = rows_.item_of(domain);
      RowExtras extras;
      extras.tooltip_from = box;
      rows_.add(b, item, (name.empty() ? std::string() : name.substr(0, name.find(':')) + loc::current().punctuation().list) +
                             game::speakable(game::raw_text(domain)), extras);
    }
  }
  // A realm with a treasury of its own (the Papacy, an administrative realm): its gold, beside the domain.
  if (const Widget icon = part(realm, "treasury_icon"))
    if (const Widget box = game::parent(icon)) {
      rows_.add_resource(b, box);
      // Beside it, a trading realm's: its company's size, the highest category of its trade goods, its profit routes
      // (each a box with a number, named by its tooltip).
      bool after = false;
      if (const Widget row = game::parent(box))
        for (Widget k : game::shown_children(row)) {
          if (k == box) { after = true; continue; }
          if (!after) continue;
          for (Widget g : game::shown_children(k))
            if (!game::texts_under(g).empty()) rows_.add_resource(b, g);
        }
    }
  // A trading realm's trade posts ("1/4").
  if (const Widget icon = part(realm, "trade_post_icon"))
    if (const Widget box = game::parent(icon)) rows_.add_resource(b, box);
  // Titles and claims: their coats of arms, each named by its tooltip.
  titles_group(b, window, part(realm, "char_view_titles"), "titles", "coa_title_frame");
  titles_group(b, window, part(realm, "claims"), "claims", "claim");
  diplomacy_group(b, window, realm);
  b.pop_context();
}

// "3 Titles" or "1 Claim": its count text names the group; each coat of arms is a row.
void CharacterWindowScreen::titles_group(core::GraphBuilder& b, Widget, Widget box, const std::string& key,
                                         std::string_view coat) {
  if (!box) return;
  const std::vector<Widget> coats = game::named_under(box, coat);
  if (coats.empty()) return;
  const std::vector<Widget> texts = game::texts_under(box);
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
  views_.group(b, "realm", key, title, entries, toggle_of(key), view_of(key), false);
}

// Diplomacy: wars, alliances, truces, confederations. The window shows four, as coats of arms named by their tooltips,
// and no count of the rest; its heading's button opens the full list (and, the game's choice, the diplomatic map
// mode; closing it sets the realms map mode: accepted, the user, 2026-11-20). A group like Titles: opened, it reads
// the full list, each entry its words with the war score, when there is one.
void CharacterWindowScreen::diplomacy_group(core::GraphBuilder& b, Widget, Widget realm) {
  const Widget box = part(realm, "diplomacy");
  const Widget grid = part(box, "diplomacy_items");
  if (!grid) return;
  std::vector<Widget> entries = game::shown_children(grid);
  const Widget toggle = toggle_of("diplomacy");
  std::string title;
  if (toggle)
    for (Widget t : game::texts_under(toggle))
      if (const std::string str = game::speakable(game::raw_text(t)); !str.empty()) { title = str; break; }
  if (title.empty()) title = game::speakable(game::localize("CV_DIPLOMACY"));
  // Some realms show how many more there are ("+23" by the heading: a nomad's): then the count is said.
  if (const int more = ExpandableViews::extras_on(toggle); more > 0)
    title += loc::current().punctuation().list + std::to_string(entries.size() + static_cast<std::size_t>(more));
  views_.group(b, "realm", "diplomacy", title, entries, toggle, view_of("diplomacy"), false, true,
               [this](core::GraphBuilder& bb, Widget e) { add_diplomacy_entry(bb, e); });
}

// One entry of the full diplomacy list: its button group (the click opens the war, the alliance...), named by the
// first line of its words ("Attacking Basileus Konstantinos X in the Seljuk Invasion of Armenia", "Allied to Khan
// Ibrahim II of Transoxiana"); the rest of the words, the war score among them, is the entry's tooltip, read after.
void CharacterWindowScreen::add_diplomacy_entry(core::GraphBuilder& b, Widget entry) {
  const Widget group = game::first_where(entry, [](Widget w) { return game::class_name(w) == "CPdxGuiButtonGroup"; });
  if (!group) { views_.add_entry(b, entry, false); return; }
  std::string first;
  for (Widget t : game::texts_under(group)) {
    if (game::name(t) == "warscore") continue;   // the tooltip says it, with its name
    const core::GameText text = core::clean_game_text(game::raw_text(t));
    if (!text.lines.empty()) { first = game::speakable(text.lines.front().text); break; }
  }
  if (first.empty()) { rows_.add_tip(b, group); return; }
  game::Item item = rows_.item_of(group);
  item.kind = game::Kind::Button;
  item.button = true;
  RowExtras extras;
  extras.named_from = first;
  rows_.add(b, item, first, extras);
}

// ---- The groups' buttons and views, found again ----

Widget CharacterWindowScreen::view_of(const std::string& key) {
  const game::Surface s = surface_now();
  return game::is_widget(s.widget) ? part(s.widget, key + "_expanded") : nullptr;
}

Widget CharacterWindowScreen::toggle_of(const std::string& key) {
  const game::Surface s = surface_now();
  const Widget window = game::is_widget(s.widget) ? s.widget : nullptr;
  if (!window) return nullptr;
  if (key == "modifiers") {   // the button group around the grid
    const Widget grid = part(window, "modifiers_grid");
    for (Widget p = grid ? game::parent(grid) : nullptr; p && p != window; p = game::parent(p))
      if (game::class_name(p) == "CPdxGuiButtonGroup") return p;
    return nullptr;
  }
  if (key == "diplomacy") {   // the heading's button, the first in the box (the entries' coats come after)
    const Widget box = part(window, "diplomacy");
    return box ? game::first_where(box, [](Widget w) { return game::is_button(w); }) : nullptr;
  }
  if (key == "traits") {   // the button after the trait icons that shows them all (window_character.gui, ToggleExpandedTraits)
    const Widget box = part(window, "tutorial_highlight_traits");
    if (const Widget row = box ? game::parent(box) : nullptr)
      for (Widget k : game::shown_children(row))
        if (k != box && game::is_button(k)) return k;
    return nullptr;
  }
  if (key != "titles" && key != "claims") return nullptr;
  const Widget box = part(window, key == "titles" ? "char_view_titles" : "claims");
  if (!box) return nullptr;
  for (Widget t : game::texts_under(box))
    if (game::speakable(game::raw_text(t)).rfind('+', 0) == 0)
      for (Widget p = game::parent(t); p && p != box; p = game::parent(p))
        if (game::is_button(p)) return p;
  return nullptr;
}

}  // namespace ck3::app
