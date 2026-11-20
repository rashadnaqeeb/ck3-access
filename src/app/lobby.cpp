// The character selection (`lobbyview` in the base layer; game/gui/multiplayer_lobby.gui): Switch Character in the
// in-game menu, and "Play as any Ruler" in New Game. The map fills the screen behind it; a character is picked by
// clicking them on the map, or from the Landless Rulers tab's list.
//
// From the picture: on the right, a panel headed with the date, two tabs (Character, Landless Rulers), the picked
// character (portrait, heir, name and age, personality traits as pictures, faith and culture, house, realm and
// government), Game Rules, "Difficulty: Normal", "Your Character" over Create your own Ruler and three small
// buttons (Merchant, Adventurer, Noble Family), and Start. Bottom middle: Random Character and Observe. Bottom
// right: the map mode buttons. Left: a column of DLC pictures. Bottom left: Open For Multiplayer and Back.
//
// Stops in the order a choice is made: the picked character (named by the date), the tabs, Start with Random
// Character and Observe, the ways to create a character, the game's options, the map modes, the DLC, and the ways
// out. A portrait is named by its tooltip's first line (the character), not by the opinion figure drawn on it; a
// trait is a line of its own, named by its tooltip; a text that only repeats the button before it is dropped.
// Escape is Back.
#include <memory>

#include "app/screens.h"
#include "app/modelled_screen.h"
#include "core/graph_builder.h"
#include "core/loc.h"

namespace ck3::app {
namespace {

using game::Widget;

class LobbyScreen : public ModelledScreen {
 public:
  LobbyScreen() : ModelledScreen("lobby", "_layer_", "lobbyview", 1) {}
  std::string screen_name() const override { return loc::text("screen.lobby"); }
  core::Key initial_focus_stop() const override { return core::Key("character"); }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    surface_ = surface;
    const Widget root = surface.widget;
    const Widget date = need(root, "header_text");
    const Widget rules = need(root, "game_rules_button");
    if (!date || !rules) return;
    const Widget tabs = game::find(root, "tab_buttons");
    const Widget heading = game::find(root, "its_you");
    const int frame = current_frame();
    const std::string start = game::speakable(game::localize("START"));

    enum Part { Exit, Dlc, Character, Tabs, Options, Create, Start, MapModes, Count };
    std::vector<Row> parts[Count];
    Part part = Exit;
    std::string dlc_heading;
    const std::vector<game::Item> items = game::items(root);
    for (std::size_t i = 0; i < items.size(); i++) {
      const game::Item& item = items[i];
      // Where the row falls: the .gui file's order is the panel's own, top to bottom, with the ways out and the DLC
      // before it and the buttons along the bottom after it.
      if (item.widget == date) { part = Character; continue; }   // the date names the character stop
      if (part == Exit && item.kind == game::Kind::Text) { part = Dlc; dlc_heading = item.label; continue; }
      if (item.widget == rules) part = Options;
      if (heading && item.widget == heading) { part = Create; continue; }   // "Your Character": the stop's name
      if (part == Create && item.button && item.label == start) part = Start;
      Part here = part;
      if (tabs && game::is_under(item.widget, tabs)) here = Tabs;
      if ((part == Start || part == MapModes) && is_map_mode_area(item)) here = MapModes;

      std::string label = nodes_.label(items, i, frame);
      RowExtras extras;
      if (item.button && game::class_name(item.widget) == "CGuiPortraitButton") {
        // a portrait's tooltip opens with the opinion of the character shown ("+100"), then names them
        for (const std::string& line : nodes_.tip_lines(item.key, item.widget, frame))
          if (!is_figure(line)) { label = line; extras.named_from = line; break; }
      }
      if (label.empty()) continue;   // a picture with nothing to say (the map modes' hidden full list)
      // A landless ruler's row opens with the opinion drawn on their portrait: the name first.
      const std::string sep = loc::current().punctuation().list;
      if (const std::size_t cut = label.find(sep); item.button && cut != std::string::npos && is_figure(label.substr(0, cut)))
        label = label.substr(cut + sep.size()) + sep + label.substr(0, cut);
      // A caption the next control says itself ("Landless Government Filter" over its dropdown).
      if (captions::is_caption(items, i)) continue;
      // "Heir" under the heir's portrait: what the portrait is
      if (game::name(item.widget) == "heir_label" && !parts[here].empty()) {
        parts[here].back().label = label + loc::current().punctuation().list + parts[here].back().label;
        continue;
      }
      if (!item.button && !parts[here].empty() && repeats(parts[here].back().label, label)) continue;
      // "Difficulty:" then "Normal": one line
      if (!item.button && !parts[here].empty() && !parts[here].back().item.button &&
          captions::without_colon(parts[here].back().label) != parts[here].back().label) {
        parts[here].back().label += " " + label;
        continue;
      }
      parts[here].push_back(Row{item, label, extras});
    }
    // The heir's small portrait comes first in the file; the character picked comes first to the ear.
    std::vector<Row>& who = parts[Character];
    for (std::size_t i = 0; i + 1 < who.size(); i++)
      if (who[i].item.key.find("/heir/") != std::string::npos && !who[i + 1].extras.named_from.empty()) {
        std::swap(who[i], who[i + 1]);
        break;
      }
    add_traits(root, parts[Character], frame);

    auto stop = [&](Part p, const char* key, const std::string& name = {}) {
      if (parts[p].empty()) return;
      b.begin_stop(core::Key(key));
      if (!name.empty()) b.push_context(name);
      for (const Row& r : parts[p]) b.add_item(ItemNodes::id(r.item, "lobby:"), nodes_.node(surface_, r.item, r.label, r.extras));
      if (!name.empty()) b.pop_context();
    };
    stop(Character, "character", game::label_of(date));
    stop(Tabs, "tabs");
    stop(Start, "start");
    stop(Create, "create", heading ? game::label_of(heading) : std::string());
    stop(Options, "options");
    stop(MapModes, "map_modes", game::speakable(game::localize("MAP_MODE")));
    stop(Dlc, "dlc", dlc_heading);
    stop(Exit, "exit");
  }

 private:
  struct Row {
    game::Item item;
    std::string label;
    RowExtras extras;
  };

  // A text that says again what the button before it says ("Briain" after "House Briain", the realm's name after
  // its coat of arms).
  static bool repeats(const std::string& before, const std::string& text) {
    return !text.empty() && before.find(text) != std::string::npos;
  }
  // "+100", "-5": an opinion drawn on a portrait
  static bool is_figure(const std::string& s) {
    std::size_t i = 0;
    if (s.compare(0, 1, "+") == 0 || s.compare(0, 1, "-") == 0) i = 1;
    else if (s.compare(0, 3, "\xE2\x88\x92") == 0) i = 3;   // the minus sign
    if (i >= s.size()) return false;
    for (; i < s.size(); i++)
      if (s[i] < '0' || s[i] > '9') return false;
    return true;
  }
  // Under the map mode buttons' own part of the .gui (`map_mode_*` and `mapmode*` names, the "Showing:" line with
  // its way back to Realms).
  static bool is_map_mode_area(const game::Item& item) {
    if (item.key.find("/map_mode") != std::string::npos || item.key.find("/mapmode") != std::string::npos) return true;
    for (Widget w = game::parent(item.widget); w; w = game::parent(w)) {
      const std::string n = game::name(w);
      if (n.rfind("map_mode", 0) == 0 || n.rfind("mapmode", 0) == 0) return true;
    }
    return false;
  }

  // The personality traits are pictures with a tooltip each (the trait's name, then what it does): a line each,
  // after the character's name.
  void add_traits(Widget root, std::vector<Row>& rows, int frame) {
    const Widget grid = game::find(root, "personality_traits");
    if (!grid) return;
    std::vector<Row> traits;
    int index = 0;
    for (Widget slot : game::shown_children(grid)) {
      const Widget tipped = game::first_where(slot, [&](Widget w) {
        return !nodes_.tip_line("lobby:trait:" + std::to_string(index) + ":" + game::class_name(w) + game::name(w), w, frame).empty();
      });
      index++;
      if (!tipped) continue;
      game::Item item;
      item.widget = tipped;
      item.kind = game::Kind::Text;
      item.key = game::path(root, tipped);
      const std::string name = nodes_.tip_line(item.key, tipped, frame);
      if (name.empty()) continue;
      RowExtras extras;
      extras.named_from = name;
      traits.push_back(Row{item, name, extras});
    }
    // after the character picked (the first portrait that is not the heir's)
    std::size_t at = 0;
    for (std::size_t i = 0; i < rows.size(); i++)
      if (!rows[i].extras.named_from.empty() && rows[i].item.key.find("/heir/") == std::string::npos) { at = i + 1; break; }
    rows.insert(rows.begin() + static_cast<long>(std::min(at, rows.size())), traits.begin(), traits.end());
  }

  ItemNodes nodes_{*this};
  game::Surface surface_;
};

}  // namespace

void register_lobby(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<LobbyScreen>());
}

}  // namespace ck3::app
