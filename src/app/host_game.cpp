// Host Game (`mainmenu_mp_game_setup` in `windows_layer`; game/gui/frontend_mp_game_setup.gui). Opened by Host Game
// on the main menu, which needs a Paradox account with a user name.
//
// From the picture: the whole screen, a painting in the middle. Down the left: the title "Host Multiplayer Game";
// "New Game" over the three start dates, the chosen one lit; "Load Saved Game" over a list of saves; Back in the
// corner. Down the right: two tabs, Game Setup and Game Info. Game Setup: "Visibility" over two round options,
// Private and Public, one filled; "Game Settings" over the Game Name and Password fields and the check box
// Auto-accept Hot Join; then the chosen start, its date over what it is about. In the bottom right corner, large,
// Host Game.
//
// What to host is the first stop, one list in two groups (the dates, the saves), starting on the chosen one. The
// tabs are the second. The tab's page is the third, one flat list: each heading is read on crossing into its
// group and `Ctrl+Up` / `Ctrl+Down` jump between them; the round options are radio buttons, a field takes the
// caption over it. Then Host Game, which makes the game and lets other people in, and Back (Escape).
#include <memory>

#include "app/screens.h"
#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

constexpr const char* kLayer = "windows_layer";
constexpr const char* kSurface = "mainmenu_mp_game_setup";

// A round option is two buttons in one place: the empty one, shown and clickable while the option is not the
// chosen one, and the filled one, shown while it is.
struct Radio { Widget shown = nullptr; bool chosen = false; };
Radio radio_in(Widget holder) {
  int index = 0;
  for (Widget k : game::children(holder)) {
    if (!game::is_button(k)) continue;
    if (!game::hidden(k)) return {k, index > 0};
    index++;
  }
  return {};
}

// What the Game Setup page says about the start or the save that is chosen: its last block.
std::string chosen_text(Widget window) {
  const Widget page = game::find(window, "tab_game_setup");
  if (!page) return {};
  const std::vector<Widget> blocks = game::shown_children(page);
  if (blocks.empty()) return {};
  const loc::Punctuation& p = loc::current().punctuation();
  std::string out;
  for (const game::Item& item : game::items(blocks.back())) {
    if (item.kind != game::Kind::Text || item.label.empty()) continue;
    if (!out.empty()) out += game::ends_sentence(out) ? p.words : p.sentence;
    out += item.label;
  }
  return out;
}

class HostGameScreen : public core::Screen {
 public:
  std::string_view key() const override { return "host_game"; }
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
    const Widget title = game::is_widget(s.widget) ? game::find(s.widget, "header_text") : nullptr;
    return title ? game::label_of(title) : std::string();
  }
  core::Key initial_focus_stop() const override { return core::Key("start"); }
  // Escape is the Back button's own shortcut: the game answers it.
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [] { game::keys::pass_to_game(game::keys::Escape); }}};
  }

  void build(core::GraphBuilder& b) override {
    surface_ = showing(kLayer, kSurface);
    const Widget window = surface_.widget;
    if (!game::is_widget(window)) return;
    frame_ = current_frame();
    const Widget bar = game::find(window, "header_bar");
    const Widget left = bar ? game::parent(bar) : nullptr;
    const Widget tabs = game::find(window, "tabs");
    const Widget right = tabs ? game::parent(tabs) : nullptr;
    if (!left || !right) return;

    // ---- what to host: the start dates and the saves ----
    b.begin_stop("start");
    std::string heading;
    std::vector<game::Item> below;   // what stands under the lists: Back
    const std::string left_base = game::path(window, left);
    for (Widget part : game::shown_children(left)) {
      if (part == bar) continue;
      if (game::is_text(part)) { heading = game::speakable(game::raw_text(part)); continue; }
      const std::string base = game::path(window, part);
      std::vector<game::Item> items = game::items(part);
      for (game::Item& item : items) item.key = base + item.key;
      if (!game::is_scroll_area(part)) {
        for (game::Item& item : items)
          if (item.kind == game::Kind::Button && !item.label.empty()) below.push_back(std::move(item));
        continue;
      }
      b.set_region(core::Key("host:group:" + game::name(part)));
      b.push_context(heading);
      for (const game::Item& item : items) {
        if (item.kind != game::Kind::Button || item.label.empty()) continue;
        const core::ControlId id = ItemNodes::id(item, "host:");
        auto vt = nodes_.node(surface_, item, item.label);
        // The chosen one is described at the bottom of the Game Setup page: read that after its row as well, so
        // choosing what to host does not need a trip to the other side of the screen.
        const Widget row = item.widget;
        vt->announcements.push_back(controls::tooltip_part([row, window] {
          if (!game::is_widget(row) || !game::is_button(row) || !game::pressed_in(row).value_or(false)) return std::string();
          return game::is_widget(window) ? chosen_text(window) : std::string();
        }));
        b.add_item(id, vt);
        if (item.selected.value_or(false)) b.set_start(id);
      }
      b.pop_context();
      heading.clear();
    }

    // ---- the tabs ----
    b.begin_stop("tabs").push_context(loc::text("label.tabs"), loc::text("role.list"));
    int index = 0, page_index = -1;
    for (Widget tab : game::shown_children(tabs)) {
      if (!game::is_button(tab)) continue;
      const std::string label = game::label_of(tab);
      const core::ControlId id = core::ControlId::referenced(tab, core::Key("host:tab:" + std::to_string(index)));
      b.add_item(id, controls::tab(
                         [label] { return label; },
                         [tab] { return game::is_widget(tab) && game::is_button(tab) && game::pressed_in(tab).value_or(false); },
                         [tab] { if (game::is_widget(tab) && game::is_button(tab) && !game::disabled(tab)) game::click(tab); },
                         false));   // the game marks the tab a frame after the click
      if (game::pressed_in(tab).value_or(false)) { b.set_start(id); page_index = index; }
      index++;
    }
    b.pop_context();

    // ---- the tab's page, and under it Host Game ----
    std::vector<game::Item> host;
    bool page_done = false;
    for (Widget part : game::shown_children(right)) {
      if (part == tabs) continue;
      const std::string base = game::path(window, part);
      if (game::is_button(part)) {
        host.push_back(game::describe(part, base));
        continue;
      }
      if (page_done) continue;
      page_done = true;
      b.begin_stop("page");
      // Keys carry the tab: each page remembers its own place.
      const std::string prefix = "host:page" + std::to_string(page_index) + ":";
      for (Widget section : game::shown_children(part)) add_section(b, window, section, prefix);
    }

    for (const std::vector<game::Item>* group : {&host, &below})
      for (const game::Item& item : *group) {
        b.begin_stop(core::Key("control:" + item.key));
        b.add_item(ItemNodes::id(item, "host:"), nodes_.node(surface_, item, nodes_.label(item, frame_)));
      }
  }

 private:
  // One block of a page: a heading text (when the block starts with one and has more under it), then its rows.
  void add_section(core::GraphBuilder& b, Widget window, Widget section, const std::string& prefix) {
    const std::string base = game::path(window, section);
    std::vector<game::Item> items = game::items(section);
    for (game::Item& item : items) item.key = base + item.key;
    // drop empty texts: a line the game fills only sometimes
    std::erase_if(items, [](const game::Item& i) { return i.kind == game::Kind::Text && i.label.empty(); });
    if (items.empty()) return;
    std::size_t first = 0;
    // A first text is the block's heading, unless it is a line of its own: "Version: Florin (1.21.0)" over
    // "Checksum: 8d18" is two lines, and what tells them from a heading is the value after the colon.
    const bool headed = items.size() > 1 && items[0].kind == game::Kind::Text && !caption_of_next(items, 0) &&
                        items[0].label.find(':') == std::string::npos && items[0].label.find("\xEF\xBC\x9A") == std::string::npos;
    if (headed) {
      b.set_region(core::Key(prefix + "section:" + items[0].key));
      b.push_context(items[0].label);
      first = 1;
    }
    for (std::size_t i = first; i < items.size(); i++) {
      game::Item& item = items[i];
      if (item.kind == game::Kind::Text) {
        if (caption_of_next(items, i)) continue;   // the caption over a field: the field's name
        b.add_item(ItemNodes::id(item, prefix), nodes_.node(surface_, item, item.label));
        continue;
      }
      // A round option: the button, then its caption, in a holder that carries the tooltip.
      if (item.kind == game::Kind::Button && item.label.empty() && i + 1 < items.size() &&
          items[i + 1].kind == game::Kind::Text && game::parent(items[i + 1].widget) == game::parent(item.widget)) {
        add_radio(b, game::parent(item.widget), items[i + 1].label, prefix + items[i + 1].key);
        i++;
        continue;
      }
      std::string label = item.label;
      RowExtras extras;
      if (item.kind == game::Kind::Edit && i > 0 && items[i - 1].kind == game::Kind::Text) label = items[i - 1].label;
      if (label.empty()) label = nodes_.label(item, frame_);
      // A check box's tooltip is on the row that holds it and its caption.
      if (item.kind == game::Kind::Toggle) extras.tooltip_from = game::parent(item.widget);
      b.add_item(ItemNodes::id(item, prefix), nodes_.node(surface_, item, label, extras));
    }
    if (headed) b.pop_context();
  }

  static bool caption_of_next(const std::vector<game::Item>& items, std::size_t i) {
    return i + 1 < items.size() && items[i + 1].kind == game::Kind::Edit && items[i + 1].label.empty();
  }

  void add_radio(core::GraphBuilder& b, Widget holder, const std::string& label, const std::string& key) {
    if (!holder) return;
    core::Screen* screen = this;
    auto vt = controls::choice_option(
        [label] { return label; },
        [holder] { return game::is_widget(holder) && radio_in(holder).chosen; },
        [holder] {
          if (!game::is_widget(holder)) return;
          const Radio r = radio_in(holder);
          if (r.shown && !r.chosen && !game::disabled(r.shown)) game::click(r.shown);
        });
    vt->announcements.push_back(controls::disabled_part([holder] {
      if (!game::is_widget(holder)) return true;
      const Radio r = radio_in(holder);
      return !(r.shown && game::disabled(r.shown));
    }));
    vt->on_tooltip = [screen, holder] { ItemNodes::open_tooltip(*screen, holder); };
    vt->announcements.push_back(controls::tooltip_part([holder, label] { return ItemNodes::tooltip_summary(holder, label); }));
    b.add_item(core::ControlId::referenced(holder, core::Key(key)), vt);
  }

  ItemNodes nodes_{*this};
  game::Surface surface_;
  int order_ = 0, frame_ = 0;
};

}  // namespace

void register_host_game(core::ScreenManager& screens) {
  claim(kLayer, kSurface);
  screens.register_screen(std::make_unique<HostGameScreen>());
}

}  // namespace ck3::app
