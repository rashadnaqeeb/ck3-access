// The Settings window (`jomini_settings_window` in the `confirmation` layer; game/gui/settings/setting_types.gui).
// The same window serves the main menu and the in-game menu. After wotr-access's SettingsScreen: the page tabs as
// the first stop, starting on the selected one; then the page's settings as one list; then the window's buttons,
// each a stop of its own. Unlike wotr-access the list is FLAT (the user, 2026-11-18): its sections there are
// trees to open and close, but this game's groups are small, often a single setting. A group's heading is read on
// crossing into it, and Ctrl+Up / Ctrl+Down jump between headings.
//
// The game lays a setting out as separate widgets: a title text (`setting_title`, which also carries the tooltip
// and a "*" when the setting needs a restart) followed by the control (`setting_bool`, `setting_value`,
// `setting_enum`, `setting_callback`). Here the two are one row: "Tooltip Delay, slider, 0.10 seconds".
// Widgets are found by the names the .gui file gives them and by what they are, never by position.
#include <memory>

#include "app/screens.h"
#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "core/overlay_screens.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

constexpr const char* kLayer = "confirmation";
constexpr const char* kSurface = "jomini_settings_window";

std::vector<Widget> visible_children(Widget w) {
  std::vector<Widget> out;
  for (Widget k : game::children(w))
    if (!game::hidden(k)) out.push_back(k);
  return out;
}

// The parts of the window every build needs.
struct Layout {
  Widget grid = nullptr;       // `settings`: one child per section
  Widget content = nullptr;    // holds the tab row and the scrolling list
  std::vector<Widget> tabs;
  int page = -1;               // the tab that is pressed in
};

Layout read_layout(Widget window) {
  Layout l;
  l.grid = game::find(window, "settings");
  if (!l.grid) return l;
  Widget area = game::parent(l.grid);
  for (int i = 0; area && !game::is_scroll_area(area) && i < 10; i++) area = game::parent(area);
  if (!area) return l;
  l.content = game::parent(area);
  if (!l.content) return l;
  // The tabs are the buttons beside the list that can be pressed in.
  for (Widget row : visible_children(l.content)) {
    if (row == area) continue;
    for (Widget b : visible_children(row)) {
      if (!game::is_button(b)) continue;
      const std::optional<bool> in = game::pressed_in(b);
      if (!in) continue;
      if (*in) l.page = static_cast<int>(l.tabs.size());
      l.tabs.push_back(b);
    }
  }
  return l;
}

// What makes a row a control: the first of these found under the row's widget.
struct Control {
  Widget widget = nullptr;
  bool segmented = false;   // `segmented_control`: one button per option, drawn side by side
};
Control find_control(Widget w, int depth = 0) {
  if (depth > 12 || game::hidden(w)) return {};
  if (game::name(w) == "segmented_control") return {w, true};
  if (game::is_slider(w) || game::is_dropdown(w) || game::is_button(w) || game::is_editbox(w)) return {w, false};
  for (Widget k : game::children(w))
    if (Control c = find_control(k, depth + 1); c.widget) return c;
  return {};
}

// A segmented control's options: per option a holder with two buttons, the plain one shown while the option is
// not the chosen one and the lit one while it is.
struct Segment { Widget button = nullptr; std::string label; bool chosen = false; };
std::vector<Segment> segments(Widget grid) {
  std::vector<Segment> out;
  for (Widget holder : visible_children(grid)) {
    const std::vector<Widget> buttons = game::children(holder);
    for (std::size_t i = 0; i < buttons.size(); i++) {
      if (game::hidden(buttons[i]) || !game::is_button(buttons[i])) continue;
      out.push_back({buttons[i], game::label_of(buttons[i]), i > 0});
      break;
    }
  }
  return out;
}

class SettingsScreen : public core::Screen {
 public:
  std::string_view key() const override { return "settings"; }
  bool is_active() override {
    const game::Surface s = showing(kLayer, kSurface);
    if (!s.widget) return false;
    order_ = 1000 + s.order;   // among the game's other windows, in the game's own stacking order
    return true;
  }
  int layer() const override { return order_; }
  bool wrap() const override { return true; }
  // The window's own title, in the game's language.
  std::string screen_name() const override {
    const game::Surface s = showing(kLayer, kSurface);
    if (!game::is_widget(s.widget)) return {};
    const Widget title = game::find(s.widget, "header_text");
    return title ? game::label_of(title) : std::string();
  }
  // Escape is the window's own "save and close" shortcut: the game answers it.
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [] { game::keys::pass_to_game(game::keys::Escape); }}};
  }

  void build(core::GraphBuilder& b) override {
    surface_ = showing(kLayer, kSurface);
    const Widget window = surface_.widget;
    if (!game::is_widget(window)) return;
    const Layout l = read_layout(window);
    if (!l.grid) return;

    // ---- the pages ----
    b.begin_stop("tabs").push_context(loc::text("label.tabs"), loc::text("role.list"));
    for (std::size_t i = 0; i < l.tabs.size(); i++) {
      const Widget tab = l.tabs[i];
      const std::string label = game::label_of(tab);
      const core::ControlId id = core::ControlId::referenced(tab, core::Key("settings:tab:" + std::to_string(i)));
      b.add_item(id, controls::tab(
                         [label] { return label; },
                         [tab] { return game::is_widget(tab) && game::is_button(tab) && game::pressed_in(tab).value_or(false); },
                         [tab] { if (game::is_widget(tab) && game::is_button(tab) && !game::disabled(tab)) game::click(tab); },
                         false));   // the game marks the tab a frame after the click
      if (static_cast<int>(i) == l.page) b.set_start(id);
    }
    b.pop_context();

    // ---- the page's settings. Keys carry the page, so each page remembers its own place. ----
    const std::string prefix = "settings:page" + std::to_string(l.page) + ":";
    b.begin_stop("content");
    for (Widget section : visible_children(l.grid)) add_section(b, section, prefix);

    // ---- what is below the list: a note when a restart is needed, then the buttons ----
    bool below = false;
    const Widget frame = game::parent(l.content);
    for (Widget part : frame ? visible_children(frame) : std::vector<Widget>()) {
      if (part == l.content) { below = true; continue; }
      if (!below) continue;
      const std::string base = game::path(window, part);
      for (game::Item& item : game::items(part)) {
        item.key = base + item.key;
        b.begin_stop(core::Key("below:" + item.key));
        auto vt = nodes_.node(surface_, item, nodes_.label(item, current_frame()));
        vt->land_group = "settings:below";   // when Discard Changes goes away under focus, land on OK, not in the list
        b.add_item(ItemNodes::id(item, "settings"), vt);
      }
    }
  }

 private:
  void add_section(core::GraphBuilder& b, Widget section, const std::string& prefix) {
    Widget rows = nullptr;
    std::string title;
    for (Widget k : visible_children(section)) {
      if (game::name(k) == "grouping_gridbox") rows = k;
      else if (title.empty() && game::is_text(k)) title = game::speakable(game::raw_text(k));
    }
    if (!rows || title.empty()) return;
    const std::vector<Widget> parts = visible_children(rows);
    if (parts.empty()) return;   // a section with nothing to show on this machine
    // The game's heading is the group's name, read once when focus crosses into the group, and a region:
    // Ctrl+Up and Ctrl+Down jump from heading to heading. No tree: the game's groups are small (often one setting),
    // and a flat list lets type-ahead reach every setting on the page.
    b.set_region(core::Key(prefix + "section:" + title));
    b.push_context(title);
    Widget heading = nullptr;
    for (Widget part : parts) {
      if (game::name(part) == "setting_title") { heading = part; continue; }
      add_row(b, part, heading, prefix);
      heading = nullptr;
    }
    b.pop_context();
  }

  // One setting: its control under `part`, named by the title the game put before it.
  void add_row(core::GraphBuilder& b, Widget part, Widget heading, const std::string& prefix) {
    const Widget window = surface_.widget;
    const Control control = find_control(part);
    const Widget target = control.widget ? control.widget : part;
    game::Item item = game::describe(target, game::path(window, target));
    std::string label = heading ? game::speakable(game::raw_text(heading)) : std::string();
    RowExtras extras;
    if (heading) {
      extras.tooltip_from = heading;
      // The "*" beside a title: its tooltip is the game's own wording for "needs a restart".
      for (Widget mark : visible_children(heading))
        if (game::is_text(mark)) extras.description = nodes_.tip_line(item.key + ":mark", mark, current_frame());
    }
    if (!control.widget) {   // nothing to operate: read whatever text is there
      if (label.empty()) label = game::label_of(part);
      if (label.empty()) return;
      b.add_item(ItemNodes::id(item, prefix), nodes_.node(surface_, item, label, extras));
      return;
    }
    if (label.empty()) label = nodes_.label(item, current_frame());
    if (control.segmented) {
      b.add_item(ItemNodes::id(item, prefix), segmented_node(control.widget, item.key, label, extras));
      return;
    }
    if (game::is_editbox(target)) {   // typing into the game's text fields is not built yet: say what it holds
      item.kind = game::Kind::Text;
      item.button = false;
      const std::string held = game::speakable(game::raw_text(target));
      if (!held.empty()) label += loc::current().punctuation().list + held;
    }
    if (item.kind == game::Kind::Slider)
      for (Widget k : visible_children(game::parent(target)))
        if (game::is_text(k)) extras.value_text = k;
    b.add_item(ItemNodes::id(item, prefix), nodes_.node(surface_, item, label, extras));
  }

  // A segmented control reads and works as a dropdown: the chosen option is its value, Enter lists the options.
  core::NodeVtablePtr segmented_node(Widget grid, const std::string& key, const std::string& label, const RowExtras& extras) {
    std::vector<std::string> options;
    int chosen = -1;
    std::string value;
    for (const Segment& s : segments(grid)) {
      if (s.chosen) { chosen = static_cast<int>(options.size()); value = s.label; }
      options.push_back(s.label);
    }
    if (value.empty() && !options.empty()) value = options[0];
    const bool enabled = !game::disabled(grid) && options.size() > 1;
    core::Screen* screen = this;
    auto pick = [key](int index) {
      const Widget now = game::resolve(game::find_surface(kLayer, kSurface).widget, key);
      if (!now) return;
      const std::vector<Segment> all = segments(now);
      if (index < 0 || static_cast<std::size_t>(index) >= all.size()) return;
      const Segment& s = all[static_cast<std::size_t>(index)];
      if (!s.chosen && !game::disabled(s.button)) game::click(s.button);
    };
    auto vt = controls::dropdown(
        [label] { return label; }, [value] { return value; },
        [screen, label, options, chosen, pick] { core::ChoiceScreen::open(*screen, label, options, chosen, pick); },
        [enabled] { return enabled; });
    const Widget tip_from = extras.tooltip_from ? extras.tooltip_from : grid;
    vt->on_tooltip = [screen, tip_from] { ItemNodes::open_tooltip(*screen, tip_from); };
    const std::string description = extras.description;
    vt->announcements.push_back(controls::tooltip_part([tip_from, label, description] {
      const std::string tip = ItemNodes::tooltip_summary(tip_from, label);
      if (description.empty() || tip.empty()) return description + tip;
      return description + loc::current().punctuation().list + tip;
    }));
    return vt;
  }

  ItemNodes nodes_{*this};
  game::Surface surface_;   // as read by the build in progress: never used outside one
  int order_ = 0;
};

}  // namespace

void register_settings(core::ScreenManager& screens) {
  claim(kLayer, kSurface);
  screens.register_screen(std::make_unique<SettingsScreen>());
}

}  // namespace ck3::app
