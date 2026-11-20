// The Achievements window (`achievements_window` in the `confirmation` layer;
// game/gui/achievements/jomini_achievements_window.gui and jomini_achievements_types.gui). Opened from the main menu
// and from the in-game menu.
//
// From the picture: a title; "Show Achievements:" with All, Unlocked and Locked, one of them lit; a long scrolling
// list in groups by difficulty, each under a bar that says its name and how many are unlocked ("Very Easy - 6 /
// 13") and can fold the group away; in a group, one entry per achievement: its picture, bright when unlocked and
// grey when locked, its name, and under the name what has to be done for it; and Close.
//
// The filter is the first stop. The list is a TREE (the user, 2026-11-20: 218 entries in one flat list was too
// much): each group's bar is a branch, read with its count ("Very Easy - 6 / 13"), closed until Right opens it,
// so Up and Down walk the groups and typing a letter finds a group, or an entry of an open group. Which groups are
// open is the mod's own, kept while the game runs. The game's own folding (a mouse convenience) is undone as soon
// as it is seen, by the game's own click on the bar: the game then shows every entry, and the mod's tree is the only
// folding there is. An entry reads its name, then whether it is unlocked (the picture's
// own tooltip, or the game's words for it), then what it asks; Space opens that as a page, where its linked words
// can be followed.
#include <memory>
#include <unordered_set>

#include "app/screens.h"
#include "app/modelled_screen.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

constexpr const char* kLayer = "confirmation";
constexpr const char* kSurface = "achievements_window";

std::string without_colon(std::string s) {
  for (const char* colon : {":", "\xEF\xBC\x9A"}) {
    const std::string_view c(colon);
    if (s.size() >= c.size() && s.compare(s.size() - c.size(), c.size(), c) == 0) s.erase(s.size() - c.size());
  }
  return s;
}

void texts_under(Widget w, std::vector<Widget>& out, int depth = 0) {
  if (depth > 20 || game::hidden(w)) return;
  if (game::is_text(w)) { out.push_back(w); return; }
  for (Widget k : game::children(w)) texts_under(k, out, depth + 1);
}

class AchievementsScreen : public ModelledScreen {
 public:
  AchievementsScreen() : ModelledScreen("achievements", kLayer, kSurface) {}
  core::Key initial_focus_stop() const override { return core::Key("list"); }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    surface_ = surface;
    const Widget window = surface.widget;
    frame_ = current_frame();
    const Widget list = game::first_where(window, [](Widget w) { return game::is_scroll_area(w); });
    const Widget column = list ? game::parent(list) : nullptr;
    if (!column) return lacking("a scrolling list", game::first_where_any(window, [](Widget w) { return game::is_scroll_area(w); }) != nullptr);
    bool below = false;
    int stop = 0;
    for (Widget part : game::shown_children(column)) {
      if (part == list) { add_list(b, list); below = true; continue; }
      if (game::name(part) == "header") continue;   // the title is the screen's name, Escape its close button
      // A row of the window: the filter ("Show Achievements:" names its buttons), the in-game state line, or Close.
      const std::string base = game::path(window, part);
      bool in_context = false, begun = false;
      for (game::Item& item : game::items(part)) {
        item.key = base + item.key;
        if (!begun) b.begin_stop(core::Key((below ? "below:" : "above:") + std::to_string(stop++)));
        begun = true;
        if (item.kind == game::Kind::Text && !in_context) {
          b.push_context(without_colon(item.label));
          in_context = true;
          continue;
        }
        const std::string label = nodes_.label(item, frame_);
        if (!label.empty()) b.add_item(ItemNodes::id(item, "achievements:"), nodes_.node(surface_, item, label));
      }
      if (in_context) b.pop_context();
    }
  }

 private:
  void add_list(core::GraphBuilder& b, Widget list) {
    b.begin_stop("list");
    const Widget window = surface_.widget;
    const std::string base = game::path(window, list);
    for (game::Item& bar : game::items(list)) {
      if (bar.kind != game::Kind::Button || bar.label.empty()) continue;   // a group's bar: the only captioned buttons
      const Widget group = game::parent(bar.widget);
      if (!group) continue;
      bar.key = base + bar.key;
      // The group's entries are in the box after the bar; the game hides the box while the group is folded.
      std::vector<Widget> entries;
      for (Widget k : game::shown_children(group))
        if (k != bar.widget && !game::is_button(k))
          for (Widget entry : game::shown_children(k)) entries.push_back(entry);
      const std::string key = bar.key;
      core::NodeVtablePtr bar_node = nodes_.node(surface_, bar, bar.label);
      if (entries.empty()) {   // folded in the game, with the mouse: CALLS THE ENGINE, once until it shows again
        if (unfolding_.insert(key).second && bar_node->on_activate) bar_node->on_activate();
      } else {
        unfolding_.erase(key);
      }
      b.set_region(core::Key("achievements:group:" + key));
      auto header = controls::group([label = bar.label] { return label; });
      header->on_tooltip = bar_node->on_tooltip;
      header->on_expand = [this, key] { open_.insert(key); };
      header->on_collapse = [this, key] { open_.erase(key); };
      b.begin_group(ItemNodes::id(bar, "achievements:"), header, open_.count(key) != 0);
      // an entry's identity is its place in its group (game::path would name every sibling for every entry)
      int index = 0;
      for (Widget entry : entries) add_entry(b, entry, key + ":" + std::to_string(index++));
      b.end_group();
    }
  }

  void add_entry(core::GraphBuilder& b, Widget entry, const std::string& key) {
    std::vector<Widget> texts;
    texts_under(entry, texts);
    if (texts.empty()) return;
    const Widget name = texts[0];
    const Widget about = texts.size() > 1 ? texts[1] : nullptr;
    std::string label = game::speakable(game::raw_text(name));
    if (label.empty()) return;
    const std::string state = state_of(entry);
    if (!state.empty()) label += loc::current().punctuation().list + state;
    core::Screen* screen = this;
    auto vt = controls::text([label] { return label; }, [screen, name, entry] { ItemNodes::open_tooltip(*screen, name, entry); });
    const std::string plain = game::speakable(game::raw_text(name));
    vt->search_text = [plain] { return plain; };
    // After the row: what it asks, then what the name's own tooltip adds (when and how it was done).
    vt->announcements.push_back(controls::tooltip_part([about, name, plain] {
      std::string out = about && game::is_widget(about) && game::is_text(about) ? game::speakable(game::raw_text(about)) : std::string();
      const std::string more = ItemNodes::tooltip_summary(name, plain, out);
      if (!more.empty()) out += (out.empty() ? "" : game::ends_sentence(out) ? loc::current().punctuation().words : loc::current().punctuation().sentence) + more;
      return out;
    }));
    b.add_item(core::ControlId::referenced(entry, core::Key("achievements:" + key)), vt);
  }

  // Unlocked or locked, in the game's words. The entry's picture is one of several the .gui file stacks: a plain
  // picture while the achievement is unlocked, a greyed button with the tooltip "Achievement locked" while it is
  // not, and another button while it cannot be earned in this campaign. A button says its own tooltip; the plain
  // picture is the unlocked one. The tooltips are the same for every entry, so each is asked for once.
  std::string state_of(Widget entry) {
    const Widget picture = game::first_where(entry, [](Widget w) {
      return game::is_button(w) || game::class_name(w) == "CPdxGuiIcon";
    });
    const Widget holder = picture ? game::parent(picture) : nullptr;
    if (!holder) return {};
    std::string out;
    bool any_button = false;
    int index = 0;
    for (Widget k : game::shown_children(holder)) {
      const int i = index++;
      if (!game::is_button(k)) continue;
      any_button = true;
      const std::string said = nodes_.tip_line("achievements:state:" + std::to_string(i), k, frame_);
      if (!said.empty()) out += (out.empty() ? "" : loc::current().punctuation().list) + said;
    }
    if (!any_button) out = game::speakable(game::localize("ACHIEVEMENT_UNLOCKED"));
    return out;
  }

  ItemNodes nodes_{*this};
  std::unordered_set<std::string> open_;        // the groups opened, by their bar's key
  std::unordered_set<std::string> unfolding_;   // the groups folded in the game whose bar has been clicked
  game::Surface surface_;
  int frame_ = 0;
};

}  // namespace

void register_achievements(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<AchievementsScreen>());
}

}  // namespace ck3::app
