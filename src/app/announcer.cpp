#include "app/announcer.h"

#include <set>
#include <string>
#include <vector>

#include "app/hud_rows.h"
#include "app/speech.h"
#include "app/surface_screen.h"
#include "core/message_builder.h"
#include "core/game_text.h"
#include "core/loc.h"

namespace ck3::app::announcer {
namespace {

using game::Widget;

struct Seen {
  bool primed = false;           // the first look of a game is not news
  std::set<std::string> messages, alerts, offers;
  std::size_t alert_count = 0, offer_count = 0;
  std::string achievements;      // what the achievement pop-up says now
};
Seen g;
int g_tick = 0;

std::string text_of(Widget under, std::string_view name) {
  const Widget w = under ? game::find_any(under, name) : nullptr;
  return w && game::is_text(w) ? game::speakable(game::raw_text(w)) : std::string();
}

// The feed's messages as "title|date|description", and their titles. The description is in the key because the
// game merges a message of a "combine into one" type into the entry already there, rewriting its description ("You,
// Ulf and 2 others ...") with no new entry: that is news too (the user, 2026-11-20).
std::vector<std::pair<std::string, std::string>> feed() {
  std::vector<std::pair<std::string, std::string>> out;
  const game::Surface s = hud_rows::part("bottom", "message_feed_widget");
  const Widget list = game::is_widget(s.widget) ? game::find(s.widget, "message_feed") : nullptr;
  if (!list) return out;
  for (Widget e : game::shown_children(list)) {
    const Widget header = game::find(e, "header");
    if (!header) continue;
    const std::string title = text_of(header, "title");
    if (!title.empty()) out.emplace_back(title + "|" + text_of(header, "date") + "|" + text_of(e, "text"), title);
  }
  return out;
}

std::vector<Widget> grid_buttons(std::string_view grid) {
  std::vector<Widget> out;
  const game::Surface top = hud_rows::part("hud_layer", "ingame_topbar");
  const Widget g = game::is_widget(top.widget) ? game::find(top.widget, grid) : nullptr;
  if (!g) return out;
  for (Widget entry : game::shown_children(g))
    if (Widget b = game::first_where(entry, [](Widget w) { return game::is_button(w); })) out.push_back(b);
  return out;
}

// CALLS THE ENGINE (tooltips), only when the grid's count changed: the names of its entries now, and what is new.
void look_at(std::string_view grid, std::size_t& count, std::set<std::string>& seen, const char* kind_key, bool speak) {
  const std::vector<Widget> buttons = grid_buttons(grid);
  if (buttons.size() == count) return;
  count = buttons.size();
  std::set<std::string> now;
  for (Widget b : buttons) {
    const core::GameText t = core::clean_game_text(game::tooltip(b));
    if (t.lines.empty()) continue;
    const std::string name = t.lines.front().text;
    now.insert(name);
    if (speak && !seen.count(name)) speech::speak(loc::text(kind_key, {{"title", name}}), false);
  }
  seen = std::move(now);
}

// The achievement pop-up (game/gui/achievements/popup.gui, `achievement_popup_window`, on whichever layer the game
// gives it): "Achievement Unlocked" and the achievement's name, said once. It is no window to navigate: it is taken
// from the fallback, which would otherwise give it the keyboard while it shows.
void achievements(bool speak) {
  std::string said;
  for (const game::Surface& s : surfaces_now()) {
    if (s.name != "achievement_popup_window" || !game::is_widget(s.widget)) continue;
    claim(s.layer, s.name);
    core::MessageBuilder m;
    for (const game::Item& item : game::items(s.widget))
      if (!item.label.empty()) m.list_item().fragment(item.label);   // the entry is a button around its texts
    said = m.build();
  }
  if (speak && !said.empty() && said != g.achievements) speech::speak(said, false);
  g.achievements = said;
}

}  // namespace

void tick(bool in_game) {
  if (!in_game) { if (g.primed) g = Seen{}; return; }
  if (++g_tick % 10 != 0) return;   // a few times a second is soon enough for news
  const bool speak = g.primed;
  std::set<std::string> now;
  for (const auto& [key, title] : feed()) {
    now.insert(key);
    if (speak && !g.messages.count(key)) speech::speak(loc::text("announce.message", {{"title", title}}), false);
  }
  g.messages = std::move(now);
  look_at("diplomatic_items", g.offer_count, g.offers, "announce.offer", speak);
  look_at("alert_items", g.alert_count, g.alerts, "announce.alert", speak);
  achievements(true);   // an achievement is news even on the first look
  g.primed = true;
}

void reset() {
  g = Seen{};
  g_tick = 0;
}

}  // namespace ck3::app::announcer
