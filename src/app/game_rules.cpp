// The Game Rules window (`game_rules` in the `confirmation` layer; game/gui/game_rules.gui). Opened from the main
// menu, from the new game screens and, read-only, from the in-game menu.
//
// The window's list is a grid that builds widgets only for the rules in view, so the rules are NOT read from the
// screen: they come from the object behind the window (game/rules.h), all of them, whatever is scrolled where. The
// game's own list is scrolled to follow focus, so that what is on screen is what is being read.
//
// Stops: Ironman and Achievements; the saved presets; the category filter; the rules, one row each ("Difficulty,
// combo box, Normal", then what the chosen setting does); then the window's buttons, each a stop of its own.
// Save opens the Save Preset window, a second screen here (PresetScreen).
// A rule's row is a dropdown: the game shows the chosen setting between two arrows, which is a list to pick from
// one at a time. Enter lists every setting with what it does. Nothing takes effect until Apply.
#include <memory>

#include "app/screens.h"
#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "core/overlay_screens.h"
#include "game/keys.h"
#include "game/rules.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;
namespace rules = game::rules;

constexpr const char* kLayer = "confirmation";
constexpr const char* kSurface = "game_rules";
constexpr const char* kRuleKey = "rules:rule:";   // + the rule's name in the game's files

std::vector<Widget> visible_children(Widget w) {
  std::vector<Widget> out;
  for (Widget k : game::children(w))
    if (!game::hidden(k)) out.push_back(k);
  return out;
}

// The first visible widget at or under `w` that `is` says yes to.
template <class Is>
Widget first(Widget w, Is is, int depth = 0) {
  if (depth > 40 || game::hidden(w)) return nullptr;
  if (is(w)) return w;
  for (Widget k : game::children(w))
    if (Widget found = first(k, is, depth + 1)) return found;
  return nullptr;
}

// The window's parts that every build needs.
struct Layout {
  Widget area = nullptr;   // the scrolling list
  Widget grid = nullptr;   // the grid in it: its children are the rules in view
  Widget main = nullptr;   // the column that holds everything: header, options, list, buttons
};
Layout read_layout(Widget window) {
  Layout l;
  l.area = first(window, [](Widget w) { return game::is_scroll_area(w); });
  if (!l.area) return l;
  l.grid = first(l.area, [](Widget w) { return game::is_grid(w); });
  l.main = game::parent(l.area);
  return l;
}

// Ironman is on when the button the window offers is the one to turn it off (the .gui file's `disable`).
Widget ironman_button(Widget ironman) {
  const Widget buttons = game::find(ironman, "buttons");
  return buttons ? first(buttons, [](Widget w) { return game::is_button(w); }) : nullptr;
}

// What a setting says after its row: what it does, and the game's own warning when it turns achievements off.
std::string describe(const std::string& description, bool blocks_achievements) {
  std::string out = game::speakable(description);
  if (!blocks_achievements) return out;
  const std::string warning = game::speakable(game::localize("GAME_RULE_BLOCKS_ACHIEVEMENTS"));
  if (warning.empty()) return out;
  if (out.empty()) return warning;
  const loc::Punctuation& p = loc::current().punctuation();
  return out + (game::ends_sentence(out) ? p.words : p.sentence) + warning;
}

rules::Rule rule_now(const std::string& key) {
  for (rules::Rule& r : rules::visible())
    if (r.key == key) return std::move(r);
  return {};
}

class GameRulesScreen : public core::Screen {
 public:
  std::string_view key() const override { return "game_rules"; }
  bool is_active() override {
    const game::Surface s = showing(kLayer, kSurface);
    if (!s.widget) return false;
    order_ = 1000 + s.order;
    return true;
  }
  int layer() const override { return order_; }
  bool wrap() const override { return true; }
  std::string screen_name() const override {
    const game::Surface s = showing(kLayer, kSurface);
    if (!game::is_widget(s.widget)) return {};
    const Widget title = game::find(s.widget, "header_text");
    return title ? game::label_of(title) : std::string();
  }
  core::Key initial_focus_stop() const override { return core::Key("rules"); }
  // Escape is the window's own shortcut for closing: the game answers it.
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [] { game::keys::pass_to_game(game::keys::Escape); }}};
  }

  void build(core::GraphBuilder& b) override {
    surface_ = showing(kLayer, kSurface);
    const Widget window = surface_.widget;
    if (!game::is_widget(window)) return;
    const Layout l = read_layout(window);
    if (!l.main) return;

    bool below = false;
    int stop = 0;
    for (Widget part : visible_children(l.main)) {
      if (part == l.area) {
        add_rules(b, l);
        below = true;
      } else if (game::name(part) == "header") {
        continue;   // the title is the screen's name, and Escape is its close button
      } else if (below) {
        // the window's buttons: each a stop, as in Settings
        const std::string base = game::path(window, part);
        for (game::Item& item : game::items(part)) {
          item.key = base + item.key;
          b.begin_stop(core::Key("below:" + item.key));
          b.add_item(ItemNodes::id(item, "rules:"), nodes_.node(surface_, item, nodes_.label(item, current_frame())));
        }
      } else {
        // above the list: the row that holds Ironman and Achievements, the presets and the filter
        for (Widget group : visible_children(part)) {
          if (game::name(group) == "ironman_and_achievements") {
            b.begin_stop("status");
            add_status(b, group);
          } else {
            b.begin_stop(core::Key("options:" + std::to_string(stop++)));
            add_options(b, group);
          }
        }
      }
    }
  }

  // Focus is on a rule: scroll the game's list to it.
  void follow(const std::string& rule_key) {
    const game::Surface s = showing(kLayer, kSurface);
    if (!game::is_widget(s.widget)) return;
    const Layout l = read_layout(s.widget);
    if (!l.grid) return;
    const std::vector<rules::Rule> all = rules::visible();
    for (std::size_t i = 0; i < all.size(); i++)
      if (all[i].key == rule_key) game::scroll_grid_to(l.grid, static_cast<int>(i), static_cast<int>(all.size()));
  }

 private:
  // "Ironman, toggle, off" while the window offers the button to change it, else "Ironman, Disabled"; then
  // "Achievements, Available". Each has the game's tooltip, which says why.
  void add_status(core::GraphBuilder& b, Widget group) {
    core::Screen* screen = this;
    if (const Widget ironman = game::find(group, "ironman")) {
      std::vector<std::string> texts;
      collect_texts(ironman, texts);
      const std::string name = texts.empty() ? std::string() : texts[0];
      if (ironman_button(ironman) && !name.empty()) {
        auto vt = controls::toggle(
            [name] { return name; },
            [ironman] {
              if (!game::is_widget(ironman)) return false;
              const Widget button = ironman_button(ironman);
              return button && game::name(button) == "disable";
            },
            [ironman] {
              if (!game::is_widget(ironman)) return;
              const Widget button = ironman_button(ironman);
              if (button && !game::disabled(button)) game::click(button);
            },
            {}, {}, false);   // the game swaps the button a frame later: the new state is spoken when it shows
        vt->on_tooltip = [screen, ironman] { ItemNodes::open_tooltip(*screen, ironman); };
        vt->announcements.push_back(
            controls::tooltip_part([ironman, name] { return ItemNodes::tooltip_summary(ironman, name); }));
        b.add_item(core::ControlId::referenced(ironman, core::Key("rules:ironman")), vt);
      } else {
        add_status_line(b, ironman, "rules:ironman");
      }
    }
    if (const Widget achievements = game::find(group, "achievements")) add_status_line(b, achievements, "rules:achievements");
  }

  // A panel of two texts ("Achievements" over "Available") as one line, with the panel's tooltip.
  void add_status_line(core::GraphBuilder& b, Widget panel, const char* key) {
    core::Screen* screen = this;
    const std::string label = game::label_of(panel);
    if (label.empty()) return;
    auto vt = controls::text([panel, label] { return game::is_widget(panel) ? game::label_of(panel) : label; },
                             [screen, panel] { ItemNodes::open_tooltip(*screen, panel); });
    // the tooltip repeats the panel's first word as its title: not read twice
    std::vector<std::string> texts;
    collect_texts(panel, texts);
    const std::string title = texts.empty() ? label : texts[0];
    vt->announcements.push_back(
        controls::tooltip_part([panel, label, title] { return ItemNodes::tooltip_summary(panel, label, title); }));
    b.add_item(core::ControlId::referenced(panel, core::Key(key)), vt);
  }

  static void collect_texts(Widget w, std::vector<std::string>& out, int depth = 0) {
    if (depth > 20 || game::hidden(w)) return;
    if (game::name(w) == "buttons") return;   // a button's caption is not the panel's text
    if (game::is_text(w)) {
      std::string t = game::speakable(game::raw_text(w));
      if (!t.empty()) out.push_back(std::move(t));
    }
    for (Widget k : game::children(w)) collect_texts(k, out, depth + 1);
  }

  // The presets (a dropdown the game gives no name, then Save and Delete) or the filter (its title, then the
  // dropdown): a text is the name of the control that follows it.
  void add_options(core::GraphBuilder& b, Widget group) {
    const Widget window = surface_.widget;
    const std::string base = game::path(window, group);
    std::vector<game::Item> items = game::items(group);
    bool has_button = false;
    for (const game::Item& item : items) has_button |= item.kind == game::Kind::Button;
    std::string heading;
    for (game::Item& item : items) {
      item.key = base + item.key;
      if (item.kind == game::Kind::Text) {
        if (!heading.empty()) add_text(b, heading, item);   // two texts in a row: the first was only a text
        heading = item.label;
        continue;
      }
      std::string label = heading;
      heading.clear();
      if (label.empty()) label = nodes_.label(item, current_frame());
      // The one control here the game shows without a word: the list of saved presets, beside Save and Delete.
      if (label.empty() && item.kind == game::Kind::Dropdown && has_button) label = loc::text("rules.preset");
      b.add_item(ItemNodes::id(item, "rules:"), nodes_.node(surface_, item, label));
    }
    if (!heading.empty() && !items.empty()) add_text(b, heading, items.back());
  }
  void add_text(core::GraphBuilder& b, const std::string& label, const game::Item& from) {
    game::Item item = from;
    item.kind = game::Kind::Text;
    item.button = false;
    item.key += ":text";
    b.add_item(core::ControlId::structural(core::Key("rules:" + item.key)), nodes_.node(surface_, item, label));
  }

  void add_rules(core::GraphBuilder& b, const Layout& l) {
    b.begin_stop("rules");
    // The arrows are there only while the rules can still be changed (the host, before the game starts).
    const bool editable = l.grid && first(l.grid, [](Widget w) { return game::is_button(w); });
    for (const rules::Rule& rule : rules::visible()) add_rule(b, rule, editable);
  }

  void add_rule(core::GraphBuilder& b, const rules::Rule& rule, bool editable) {
    core::Screen* screen = this;
    const std::string key = rule.key;
    const std::string name = game::speakable(rule.name);
    if (name.empty()) return;
    // What the row says is read from the game when it is said: a choice shows at once, and a preset or Reset
    // changes many rows under focus.
    auto setting = [key] { return game::speakable(rule_now(key).setting); };
    auto description = [key] {
      const rules::Rule now = rule_now(key);
      return describe(now.description, now.blocks_achievements);
    };
    // Space: the rule's name and what the chosen setting does, as a page whose linked words can be followed.
    auto tooltip = [screen, key] {
      const rules::Rule now = rule_now(key);
      const game::Surface s = showing(kLayer, kSurface);
      ItemNodes::open_text(*screen, now.name + "\n" + now.description, s.widget);
    };
    core::NodeVtablePtr vt;
    if (editable) {
      auto open_list = [screen, key, name] {
        const rules::Rule now = rule_now(key);
        std::vector<std::string> names, descriptions;
        for (const rules::Option& o : rules::options(key)) {
          names.push_back(game::speakable(o.name));
          descriptions.push_back(describe(o.description, o.blocks_achievements));
        }
        if (names.empty()) return;
        core::ChoiceScreen::open(*screen, name, std::move(names), now.chosen,
                                 [key](int index) { rules::choose(key, index); }, {}, std::move(descriptions));
      };
      vt = controls::dropdown([name] { return name; }, setting, open_list, [options = rule.options] { return options > 1; },
                              {}, tooltip);
    } else {
      vt = controls::text(
          [name, setting] {
            const std::string value = setting();
            return value.empty() ? name : name + loc::current().punctuation().list + value;
          },
          tooltip);
      vt->search_text = [name] { return name; };
    }
    vt->on_tooltip = tooltip;
    vt->announcements.push_back(controls::tooltip_part(description));
    b.add_item(core::ControlId::structural(core::Key(kRuleKey + key)), vt);
  }

  ItemNodes nodes_{*this};
  game::Surface surface_;   // as read by the build in progress: never used outside one
  int order_ = 0;
};

// The Save Preset window (`game_rules_preset`, a window of its own inside the Game Rules window): the name to
// save under, the presets there already (picking one puts its name in the field, to overwrite or delete it), then
// Delete and Save. Escape is the game's shortcut for closing it.
class PresetScreen : public core::Screen {
 public:
  std::string_view key() const override { return "game_rules_preset"; }
  bool is_active() override {
    const game::Surface s = showing(kLayer, kSurface);
    if (!window(s)) return false;
    order_ = 1001 + s.order;   // over the Game Rules window it belongs to
    return true;
  }
  int layer() const override { return order_; }
  bool wrap() const override { return true; }
  std::string screen_name() const override {
    const Widget w = window(showing(kLayer, kSurface));
    const Widget title = w ? game::find(w, "header_text") : nullptr;
    return title ? game::label_of(title) : std::string();
  }
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [] { game::keys::pass_to_game(game::keys::Escape); }}};
  }

  void build(core::GraphBuilder& b) override {
    surface_ = showing(kLayer, kSurface);
    const Widget w = window(surface_);
    if (!w) return;
    const std::string base = game::path(surface_.widget, w);
    std::string heading;
    int stop = 0;
    bool in_list = false;
    for (game::Item& item : game::items(w)) {
      if (item.key.find("/header/") != std::string::npos) continue;   // the title and the close button
      item.key = base + item.key;
      if (item.kind == game::Kind::Text) { heading = item.label; continue; }
      // A text is the name of the control after it ("Save preset as:").
      std::string label = heading;
      heading.clear();
      if (label.empty()) label = nodes_.label(item, current_frame());
      // The presets are one list; everything else is a stop of its own.
      const bool listed = item.key.find("ScrollArea") != std::string::npos;
      if (!listed || !in_list) b.begin_stop(core::Key("preset:" + std::to_string(stop++)));
      in_list = listed;
      b.add_item(ItemNodes::id(item, "preset:"), nodes_.node(surface_, item, label));
    }
  }

 private:
  static Widget window(const game::Surface& s) {
    return game::is_widget(s.widget) ? game::find(s.widget, "game_rules_preset") : nullptr;
  }
  ItemNodes nodes_{*this};
  game::Surface surface_;
  int order_ = 0;
};

GameRulesScreen* g_screen = nullptr;   // owned by the screen manager, which lives as long as the core runs

}  // namespace

void register_game_rules(core::ScreenManager& screens) {
  g_screen = nullptr;
  if (!rules::ready()) return;   // the fallback reads what is on screen instead
  claim(kLayer, kSurface);
  auto screen = std::make_unique<GameRulesScreen>();
  g_screen = screen.get();
  screens.register_screen(std::move(screen));
  screens.register_screen(std::make_unique<PresetScreen>());
}

void follow_game_rules(const core::ControlId& focus) {
  if (!g_screen) return;
  const std::string& key = focus.structural_key().text();
  const std::string_view prefix = kRuleKey;
  if (key.compare(0, prefix.size(), prefix) == 0) g_screen->follow(key.substr(prefix.size()));
}

}  // namespace ck3::app
