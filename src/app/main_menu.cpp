// The main menu: the first modelled screen. The surface is `mainmenu_panel_bottom` in the base layer
// (game/gui/frontend_main.gui). The rows come from the same scan the fallback uses; what this adds is the order and
// the grouping a player wants: the menu itself first with focus on Continue, its two headed sections read as groups,
// the smaller buttons as their own stop, then the Character of the Week, the links, and the version line.
// Widgets are found by the names the .gui file gives them, never by position.
#include <map>

#include "app/screens.h"
#include "app/modelled_screen.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "game/frontend.h"

namespace ck3::app {
namespace {

constexpr const char* kLayer = "_layer_";
constexpr const char* kSurface = "mainmenu_panel_bottom";

bool contains(const std::string& s, std::string_view part) { return s.find(part) != std::string::npos; }
bool ends_with(const std::string& s, std::string_view end) {
  return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}
std::string parent_path(const std::string& key) { return key.substr(0, key.rfind('/')); }

class MainMenuScreen : public ModelledScreen {
 public:
  MainMenuScreen() : ModelledScreen("main_menu", kLayer, kSurface, 1) {}
  std::string screen_name() const override { return loc::text("screen.main_menu"); }
  // Nothing is behind the main menu: Escape does nothing here.
  std::vector<core::ScreenAction> actions() override { return {}; }
  // The menu fades in after the version line and the links are already there: land on the menu all the same.
  core::Key initial_focus_stop() const override { return core::Key("menu"); }
  // Load, New Game and the multiplayer screens replace the menu and Escape brings it back: be where the player was.
  bool keep_state_on_pop() const override { return true; }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    surface_ = surface;
    // Each time the menu comes up the game shows "Continue, disabled, No Save Game found" for a moment while it
    // looks through the saves again (about a second with 75 cloud saves; CFrontEndLoadView::CanDoContinue is "the
    // list is loaded and has a save"), then swaps the button for the real one. Saying that would be saying
    // something false: wait for the list to be read (the game's own flag, game/frontend.h). With no save at all the
    // menu is read then. Where the flag cannot be read the menu is read as it shows.
    if (game::find(surface.widget, "continue_button_disabled") && game::frontend::saves_listed() == false)
      return waiting("the list of saves");
    std::vector<game::Item> menu, more, character, links, version;
    bool past_exit = false;
    for (game::Item& item : game::items(surface.widget)) {
      if (contains(item.key, "/menu_portrait_")) continue;   // the three portraits behind the menu: decoration
      if (contains(item.key, "/left_panel/")) {
        (past_exit ? more : menu).push_back(item);
        if (ends_with(item.key, "/exit_game_button")) past_exit = true;
      } else if (contains(item.key, "/challenge_character/")) character.push_back(std::move(item));
      else if (ends_with(item.key, "/copy_build_version")) version.push_back(std::move(item));
      else links.push_back(std::move(item));
    }
    // The menu fades in after the links and the version line (coming back from Credits; at start-up in the VM, many
    // seconds later): a screen built from those alone would put focus on the version line. Wait for the menu, for as
    // long as it takes: it is in the window, only not shown yet. (The navigator would also move focus to the menu
    // once it came, but after saying the version line first.)
    if (menu.empty()) return lacking("the menu's buttons, under `left_panel`", game::find_any(surface.widget, "left_panel") != nullptr);

    b.begin_stop("menu");
    add_sections(b, menu);
    b.begin_stop("more");
    add_plain(b, more);
    if (!character.empty()) {
      b.begin_stop("character");
      // The panel's first text is its title ("Character of the Week"): the group's name, read once on entering.
      std::size_t first = 0;
      if (!character[0].button) { b.push_context(character[0].label); first = 1; }
      for (std::size_t i = first; i < character.size(); i++) {
        if (is_achievement(character[i])) add_achievement(b, character[i]);
        else add(b, character[i]);
      }
      if (first == 1) b.pop_context();
    }
    b.begin_stop("links");
    add_headed_groups(b, links);
    b.begin_stop("version");
    add_plain(b, version);
  }

 private:
  void add(core::GraphBuilder& b, const game::Item& item) {
    const std::string label = nodes_.label(item, current_frame());
    if (label.empty()) return;   // a picture with no text and no tooltip says nothing: not a row
    // Continue is two buttons, one shown while there is a save to continue and one while there is none (which is
    // also the case for a moment each time the menu comes back). One identity for both keeps focus on Continue.
    game::Item same = item;
    constexpr std::string_view kNoSave = "/continue_button_disabled";
    if (ends_with(same.key, kNoSave)) same.key = same.key.substr(0, same.key.size() - kNoSave.size()) + "/continue_button";
    // Account is a button around a small picture and a caption. The picture (`account`, a green dot on it while
    // logged in) carries the tooltip that says which: "Logged in" or "Open Login window".
    RowExtras extras;
    if (item.button) extras.tooltip_from = game::find(item.widget, "account");
    b.add_item(core::ControlId::referenced(item.widget, core::Key("main_menu" + same.key)),
               nodes_.node(surface_, item, label, extras));
  }
  // The .gui file lays each suggested achievement out as `container = { icon  highlight_icon }`, with no names: a
  // textless picture button directly inside a container. (The dynasty's coat of arms is a button group, the
  // portrait a portrait button.)
  static bool is_achievement(const game::Item& item) {
    if (!item.button || !item.label.empty()) return false;
    const std::size_t last = item.key.rfind('/');
    if (last == std::string::npos || last == 0) return false;
    const std::size_t before = item.key.rfind('/', last - 1);
    if (before == std::string::npos) return false;
    return item.key.compare(last + 1, 17, "CPdxGuiPushButton") == 0 && item.key.compare(before + 1, 16, "CPdxGuiContainer") == 0;
  }
  // An achievement the game suggests for the Character of the Week: a picture whose tooltip is the status ("Achievement
  // locked"), the achievement's name and what it asks. Not a button (the .gui file gives it no click): a line named
  // after the achievement, the status and the task read after it like any tooltip.
  void add_achievement(core::GraphBuilder& b, game::Item item) {
    const std::vector<std::string>& lines = nodes_.tip_lines(item.key, item.widget, current_frame());
    if (lines.size() < 2) { add(b, item); return; }   // not the tooltip an achievement has: read it as it is
    const std::string name = lines[1];
    item.kind = game::Kind::Text;
    item.button = false;
    RowExtras extras;
    extras.named_from = name;
    b.add_item(ItemNodes::id(item, "main_menu"),
               nodes_.node(surface_, item, loc::text("menu.suggested_achievement", {{"name", name}}), extras));
  }
  void add_plain(core::GraphBuilder& b, const std::vector<game::Item>& items) {
    for (const game::Item& item : items) add(b, item);
  }
  // A text followed by buttons that sit under the same container is that group's heading ("Single player" over
  // Continue, New Game, Load): the group is entered and left by where the buttons are, not by counting.
  void add_sections(core::GraphBuilder& b, const std::vector<game::Item>& items) {
    // Each headed group is also a region, and so is whatever stands outside one (Exit to Desktop): Ctrl+Up and
    // Ctrl+Down jump from group to group.
    std::string scope;
    b.set_region(core::Key("loose:start"));
    for (const game::Item& item : items) {
      if (!scope.empty() && item.key.compare(0, scope.size() + 1, scope + "/") != 0) {
        b.pop_context();
        b.set_region(core::Key("loose:" + scope));
        scope.clear();
      }
      if (!item.button) {
        if (!scope.empty()) b.pop_context();
        scope = parent_path(item.key);
        b.set_region(core::Key(scope));
        b.push_context(item.label);
        continue;
      }
      add(b, item);
    }
    if (!scope.empty()) b.pop_context();
  }
  // Headings set apart from the buttons they name (SOCIALS and DLC above two rows of pictures): when there are as
  // many headings as rows of buttons, each heading names its row; otherwise everything is read in order.
  void add_headed_groups(core::GraphBuilder& b, const std::vector<game::Item>& items) {
    std::vector<const game::Item*> headings, buttons;
    for (const game::Item& item : items) (item.button ? buttons : headings).push_back(&item);
    std::vector<std::pair<std::string, std::vector<const game::Item*>>> rows;   // by the buttons' own container
    for (const game::Item* item : buttons) {
      const std::string row = row_of(item->key, buttons);
      if (rows.empty() || rows.back().first != row) rows.push_back({row, {}});
      rows.back().second.push_back(item);
    }
    if (headings.empty() || headings.size() != rows.size()) { add_plain(b, items); return; }
    for (std::size_t i = 0; i < rows.size(); i++) {
      b.set_region(core::Key(rows[i].first));
      b.push_context(headings[i]->label);
      for (const game::Item* item : rows[i].second) add(b, *item);
      b.pop_context();
    }
  }
  // The part of a button's path that tells its row from the others: the first segment below what all the buttons
  // have in common.
  static std::string row_of(const std::string& key, const std::vector<const game::Item*>& all) {
    std::size_t common = key.size();
    for (const game::Item* other : all) {
      std::size_t i = 0;
      while (i < common && i < other->key.size() && other->key[i] == key[i]) i++;
      common = i;
    }
    common = key.rfind('/', common);                      // back to a whole segment
    if (common == std::string::npos) return key;
    const std::size_t end = key.find('/', common + 1);
    return key.substr(0, end);
  }

  ItemNodes nodes_{*this};
  game::Surface surface_;   // as read by the build in progress: never used outside one
};

}  // namespace

void register_main_menu(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<MainMenuScreen>());
}

}  // namespace ck3::app
