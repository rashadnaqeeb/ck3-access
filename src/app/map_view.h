#pragma once
// The map as a tree of places, read in the hub's Map stop (docs/design-notes.md, "Mode one, the title-tree view";
// the user, 2026-11-21: the view is the Map stop itself, and the game's map modes are left out of it, kept for the
// free cursor to come). One flat list in three sections that Ctrl+Up and Ctrl+Down jump between: where you stand,
// the places under it, and its neighbours of the same level (clockwise from north, each with its direction and the
// days an army takes at 100%). Page Up goes to the de jure liege, Page Down back to the child you came up from;
// Shift+Page Up the geography tree's way (a duchy, kingdom or empire into its world region: Britannia, West Europe);
// Enter on a place under it or beside it goes there. The camera glides to each place you go to, at the zoom its
// level wants. What each row says is the game's, read when it is said; the lists are the game's data, asked again
// when you move and every two seconds while you stay.
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/graph_builder.h"
#include "core/input.h"
#include "core/map_tree.h"
#include "core/screen.h"
#include "game/map.h"
#include "game/scan.h"

namespace ck3::app {

class MapView {
 public:
  explicit MapView(core::Screen& screen);
  // The rows, into the stop the caller has begun. `near` is a widget of the HUD's, for the tooltip reader's links.
  void build(core::GraphBuilder& b, const std::string& prefix, game::Widget near);
  // Page Up and Page Down (with Shift, the geography tree's way up). Each says where it led, or why it could not.
  void up(bool geography = false);
  void down();
  // Focus came into the stop: the camera goes to where you stand.
  void entered();
  // Forget where you were (the game was left).
  void reset();

 private:
  struct Lists {
    core::map::Place place;
    std::vector<core::map::Place> children;
    std::vector<core::map::Neighbour> neighbours;
    double at = -1;        // seconds, steady clock
    int generation = -1;   // game/record.h's
  };
  // Where you stand: the last place, while it is still on the map, else the player's capital barony.
  std::optional<core::map::Place> here();
  const Lists& lists(const core::map::Place& p);
  // Go there: the camera follows, and focus lands on the new place, read in full.
  void go(const core::map::Place& p);
  std::string tooltip(const core::map::Place& p);
  // The game's name for the place, or the mod's own for a region the game leaves unnamed.
  std::string name(const core::map::Place& p);
  core::ControlId here_id(const core::map::Place& p) const;

  // The player's capital barony, asked again once per recording generation (game/record.h), so a snapshot holds it.
  uint32_t capital();
  // The game's map with the sea regions (built when first needed in a game, and for each recording).
  game::map::Source source();

  core::Screen& screen_;
  std::string prefix_;
  std::optional<core::map::Place>& here_;   // free browsing's place (map_view::place)
  std::map<core::map::Place, core::map::Place> came_up_from_;   // a place -> the child Page Up left
  uint32_t capital_ = core::map::kNoTitle;
  int capital_generation_ = -1;
  core::map::RegionTree seas_, world_;
  int regions_generation_ = -1;
  std::map<core::map::Place, core::map::Place> came_down_from_;   // a place -> the one PageDown or Enter came from
  Lists lists_;
  struct Tip { std::string text; double at; int generation; };
  std::map<core::map::Place, Tip> tips_;
};

namespace map_view {
// Page Up and Page Down, answered by the screen that has focus (the hub, in its Map stop): "map.up", "map.down".
void register_keys(core::InputManager& m);
inline constexpr std::string_view kUp = "map.up";
inline constexpr std::string_view kDown = "map.down";
inline constexpr std::string_view kUpGeography = "map.up_geography";
inline constexpr std::string_view kDownGeography = "map.down_geography";
// The geography tree as the mod nests it, for `core map_regions`: every world region with its size.
std::string describe_regions();
// Where free browsing stands ("t123", "p45"; empty for nowhere yet), and putting it back: the mod's own state a
// snapshot records, so the replay stands where the game did (app/snapshot.h).
std::string place();
void restore(const std::string& key);
}  // namespace map_view

}  // namespace ck3::app
