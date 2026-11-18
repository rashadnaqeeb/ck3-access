// Join Game: the server browser (`JominiServerBrowser` in `windows_layer`, game/gui/multiplayer_types.gui), shown
// over the multiplayer view (`JominiMultiplayerView` in `_layer_`, which holds Back and the version line). Opened
// by Join Game on the main menu, which needs a Paradox account with a user name.
//
// From the picture: the title "Join Multiplayer Game"; under "Public Games" two check boxes (No Password, Same
// Checksum), a search field with a magnifying glass, and Refresh; a row of column headings that are buttons (Game
// Name, Players, Status, Checksum, a key) and sort the list; the list, one game a row: its name, "2 / 32", "In
// Lobby" or "In Game", the checksum, a key when it needs a password, and "Join" with an arrow; under the list
// "Join Private Game": "Server ID:", a field, a paste button and Join via ID; Back in the corner.
//
// The list is the screen's one real table and where focus starts (core/graph_sheet.h): Up and Down through the
// games, each read whole (name, players, status, and the password warning when there is one), Left and Right
// through a game's columns with the column's heading; Enter on any cell joins that game, as a click on the row
// does. The filters are one stop before it, the sort buttons another (each says how the list is sorted when it
// is sorted by that column), the private game's controls one after it, then Back and the version line.
#include <algorithm>
#include <memory>

#include "app/screens.h"
#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/graph_sheet.h"
#include "core/loc.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

constexpr const char* kLayer = "windows_layer";
constexpr const char* kSurface = "JominiServerBrowser";
constexpr const char* kViewLayer = "_layer_";
constexpr const char* kView = "JominiMultiplayerView";

std::string without_colon(std::string s) {
  for (const char* colon : {":", "\xEF\xBC\x9A"}) {
    const std::string_view c(colon);
    if (s.size() >= c.size() && s.compare(s.size() - c.size(), c.size(), c) == 0) s.erase(s.size() - c.size());
  }
  while (!s.empty() && s.back() == ' ') s.pop_back();
  return s;
}

// The row of column headings: the one part of the window whose own children are buttons.
bool holds_buttons(Widget w) {
  for (Widget k : game::shown_children(w))
    if (game::is_button(k)) return true;
  return false;
}

// A sort button holds two small arrows in a box of their own, one shown while the list is sorted by its column:
// the first for ascending, the second for descending.
int sort_direction(Widget button) {
  const Widget arrows = game::first_where(button, [button](Widget w) {
    if (w == button || game::is_button(w)) return false;
    const std::vector<Widget> kids = game::children(w);
    return kids.size() == 2 && game::is_button(kids[0]) && game::is_button(kids[1]);
  });
  if (!arrows) return 0;
  const std::vector<Widget> kids = game::children(arrows);
  return !game::hidden(kids[0]) ? 1 : !game::hidden(kids[1]) ? -1 : 0;
}

// A game's row: the cells of the row's button, in the .gui file's order.
struct Row { std::string name, players, status, checksum, join; bool password = false; };
Row read_row(Widget button) {
  Row row;
  // the cells are the plain widgets of the one box in the button that holds any
  Widget box = nullptr;
  for (Widget k : game::shown_children(button)) {
    for (Widget c : game::shown_children(k))
      if (game::class_name(c) == "CPdxGuiWidget") { box = k; break; }
    if (box) break;
  }
  if (!box) return row;
  int index = 0;
  for (Widget cell : game::shown_children(box)) {
    if (game::class_name(cell) != "CPdxGuiWidget") continue;
    const Widget text = game::first_where(cell, [](Widget w) { return game::is_text(w); });
    const std::string said = text ? game::speakable(game::raw_text(text)) : std::string();
    switch (index++) {
      case 0: row.name = said; break;
      case 1: row.players = said; break;
      case 2: row.status = said; break;
      case 3: row.checksum = said; break;
      case 4: row.password = game::first_where(cell, [](Widget w) { return game::class_name(w) == "CPdxGuiIcon"; }) != nullptr; break;
      case 5: row.join = said; break;
      default: break;
    }
  }
  return row;
}

class JoinGameScreen : public core::Screen {
 public:
  std::string_view key() const override { return "join_game"; }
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
  core::Key initial_focus_stop() const override { return core::Key("games"); }
  // Escape is the Back button's own shortcut: the game answers it.
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [] { game::keys::pass_to_game(game::keys::Escape); }}};
  }

  void build(core::GraphBuilder& b) override {
    surface_ = showing(kLayer, kSurface);
    const Widget window = surface_.widget;
    if (!game::is_widget(window)) return;
    frame_ = current_frame();
    const Widget list = game::first_where(window, [](Widget w) { return game::is_scroll_area(w); });
    const Widget body = list ? game::parent(list) : nullptr;
    if (!body) return;

    std::string heading;                 // "Public Games": the list's name
    std::vector<std::string> columns;    // the sort buttons' captions: the table's headings
    bool below = false;
    for (Widget part : game::shown_children(body)) {
      if (part == list) { add_games(b, list, heading, columns); below = true; continue; }
      const std::string base = game::path(window, part);
      std::vector<game::Item> items = game::items(part);
      for (game::Item& item : items) item.key = base + item.key;
      if (!below && holds_buttons(part)) { add_sort(b, items, columns); continue; }
      if (!below) { add_filters(b, items, heading); continue; }
      add_private(b, items);
    }

    // Back and the version line belong to the view under the window.
    const game::Surface view = showing(kViewLayer, kView);
    if (game::is_widget(view.widget)) {
      std::vector<game::Item> items = game::items(view.widget);
      // Back first, the version line last, as on the main menu.
      std::stable_partition(items.begin(), items.end(), [](const game::Item& i) { return !i.label.empty() && i.key.find("copy_build_version") == std::string::npos; });
      for (const game::Item& item : items) {
        if (item.kind != game::Kind::Button) continue;
        const std::string label = nodes_.label(item, frame_);
        if (label.empty()) continue;
        b.begin_stop(core::Key("view:" + item.key));
        b.add_item(ItemNodes::id(item, "join:view:"), nodes_.node(view, item, label));
      }
    }
  }

 private:
  // The check boxes (each named by the text after it), the search field, Refresh.
  void add_filters(core::GraphBuilder& b, std::vector<game::Item>& items, std::string& heading) {
    b.begin_stop("filters");
    for (std::size_t i = 0; i < items.size(); i++) {
      game::Item& item = items[i];
      if (item.kind == game::Kind::Text) {
        if (heading.empty()) heading = item.label;   // the block's first text names the list under it
        continue;
      }
      std::string label = item.label;
      if (label.empty() && item.kind == game::Kind::Toggle && i + 1 < items.size() && items[i + 1].kind == game::Kind::Text)
        label = items[++i].label;
      if (label.empty() && item.kind == game::Kind::Edit) label = loc::text("label.search");   // a magnifying glass
      if (label.empty()) label = nodes_.label(item, frame_);
      b.add_item(ItemNodes::id(item, "join:"), nodes_.node(surface_, item, label));
    }
  }

  void add_sort(core::GraphBuilder& b, std::vector<game::Item>& items, std::vector<std::string>& columns) {
    b.begin_stop("sort");
    for (game::Item& item : items) {
      if (item.kind != game::Kind::Button) continue;
      // The last heading is a picture of a key: the game's word for what it stands for.
      columns.push_back(!item.label.empty() ? item.label : game::speakable(game::localize("JOMINI_MULTIPLAYER_GUI_SERVER_PASSWORD")));
      const std::string label = !item.label.empty() ? item.label : nodes_.label(item, frame_);
      RowExtras extras;
      if (item.label.empty()) extras.named_from = label;
      auto vt = nodes_.node(surface_, item, label, extras);
      const Widget button = item.widget;
      vt->announcements.insert(vt->announcements.begin() + 1, core::NodeAnnouncement([button] {
        if (!game::is_widget(button)) return std::string();
        const int d = sort_direction(button);
        return d > 0 ? loc::text("sort.ascending") : d < 0 ? loc::text("sort.descending") : std::string();
      }, true));
      b.add_item(ItemNodes::id(item, "join:"), vt);
    }
  }

  void add_games(core::GraphBuilder& b, Widget list, const std::string& heading, const std::vector<std::string>& columns) {
    b.begin_stop("games");
    core::GraphSheet sheet(b, "join:games:");
    // the first heading is the row's own column
    sheet.region(heading, columns.size() > 1 ? std::vector<std::string>(columns.begin() + 1, columns.end()) : std::vector<std::string>());
    const std::string needs_password = game::speakable(game::localize("JOMINI_MULTIPLAYER_GUI_SERVER_PASSWORD_PROTECTED_TOOLTIP"));
    int rows = 0;
    for (const game::Item& item : game::items(list)) {
      if (item.kind != game::Kind::Button) continue;
      const Widget button = item.widget;
      const Row row = read_row(button);
      if (row.name.empty() && row.players.empty()) continue;
      // a game can have a blank name (one did): it still needs something to be called
      const std::string name = !row.name.empty() ? row.name : loc::text("fallback.unlabelled");
      const std::string password = row.password ? needs_password : std::string();
      auto vt = controls::button(
          [name] { return name; },
          [button] { if (game::is_widget(button) && game::is_button(button) && !game::disabled(button)) game::click(button); },
          [button] { return !(game::is_widget(button) && game::disabled(button)); });
      for (const std::string& part : {row.players, row.status, password})
        if (!part.empty()) vt->announcements.push_back(core::NodeAnnouncement([part] { return part; }));
      // After the row: why it cannot be joined (the row's tooltip, which the game shows only then), or what Enter
      // does (the row's own caption, "Join").
      const std::string join = row.join;
      vt->announcements.push_back(controls::tooltip_part([button, name, join] {
        if (game::is_widget(button) && game::disabled(button)) return ItemNodes::tooltip_summary(button, name);
        return join;
      }));
      sheet.row(vt, button,
                {[s = row.players] { return s; }, [s = row.status] { return s; }, [s = row.checksum] { return s; },
                 [password] { return password; }});
      rows++;
    }
    // No rows: the list says why in its middle ("Refreshing...", "No games found").
    if (rows == 0)
      for (const game::Item& item : game::items(list))
        if (item.kind == game::Kind::Text && !item.label.empty())
          sheet.line(controls::text([label = item.label] { return label; }));
    sheet.finish();
  }

  // "Join Private Game": the Server ID field (named by the text before it), the paste button, Join via ID.
  void add_private(core::GraphBuilder& b, std::vector<game::Item>& items) {
    bool begun = false, in_context = false;
    for (std::size_t i = 0; i < items.size(); i++) {
      game::Item& item = items[i];
      if (item.kind == game::Kind::Text) {
        const bool caption = i + 1 < items.size() && items[i + 1].kind == game::Kind::Edit;
        if (caption || item.label.empty()) continue;
        if (!begun) {
          b.begin_stop("private").push_context(item.label);
          begun = in_context = true;
        }
        continue;
      }
      if (!begun) { b.begin_stop("private"); begun = true; }
      std::string label = item.label;
      if (label.empty() && item.kind == game::Kind::Edit && i > 0 && items[i - 1].kind == game::Kind::Text) label = without_colon(items[i - 1].label);
      RowExtras extras;
      if (label.empty()) { label = nodes_.label(item, frame_); extras.named_from = label; }
      b.add_item(ItemNodes::id(item, "join:"), nodes_.node(surface_, item, label, extras));
    }
    if (in_context) b.pop_context();
  }

  ItemNodes nodes_{*this};
  game::Surface surface_;
  int order_ = 0, frame_ = 0;
};

}  // namespace

void register_join_game(core::ScreenManager& screens) {
  claim(kLayer, kSurface);
  claim(kViewLayer, kView);
  screens.register_screen(std::make_unique<JoinGameScreen>());
}

}  // namespace ck3::app
