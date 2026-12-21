#pragma once
// The map as a tree of places, read in the hub's Map stop (docs/design-notes.md, "Mode one, the title-tree view";
// the user, 2026-11-21: the view is the Map stop itself, and the game's map modes are left out of it, kept for the
// free cursor to come). One flat list in three sections that Ctrl+Up and Ctrl+Down jump between: where you stand,
// the places under it, and its neighbours of the same level (clockwise from north, each with its direction and the
// days an army takes at 100%). Page Up goes to the de jure liege, Page Down back to the child you came up from;
// Shift+Page Up the geography tree's way (a duchy, kingdom or empire into its world region: Britannia, West Europe);
// with armies selected, a barony has "March here" (the game's readout of the march), which orders them there; in a
// title pick's window (Grant Titles, Revoke Title) a county and its baronies have the pick's own row, which picks it,
// and a last section lists the window's own titles; in the activity planner, while it picks a place, a barony has
// the planner's row (its own tooltip for the place), which picks it, and a last section lists the places its pins
// show;
// Enter on a place under it or beside it goes there. The camera glides to each place you go to, at the zoom its
// level wants. What each row says is the game's, read when it is said; the lists are the game's data, asked again
// when you move and every two seconds while you stay.
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/graph_builder.h"
#include "core/input.h"
#include "core/map_fields.h"
#include "core/map_tree.h"
#include "core/screen.h"
#include "game/map.h"
#include "game/scan.h"

namespace ck3::core {
struct TooltipDoc;
}

namespace ck3::app {

class MapView {
 public:
  // `free`: the hub's free browsing, one place for the whole core; else a pick's own (the army window's), which
  // opens where the pick is. `context`: whose layout its rows follow (core/map_fields.h: "map", "army" ...).
  MapView(core::Screen& screen, bool free, std::string context);
  // The view's keys (PageUp, PageDown, Shift with them, Shift+Enter and Ctrl+Enter on March here) for the screen's
  // actions(): each acts only while focus is in the Tab-stop `stop`.
  std::vector<core::ScreenAction> actions(core::Key stop);
  // Once a frame from the screen's on_update: focus coming into `stop` takes the camera to where you stand.
  void update(const core::Key& stop);
  // The rows, into the stop the caller has begun. `near` is a widget of the HUD's, for the tooltip reader's links.
  void build(core::GraphBuilder& b, const std::string& prefix, game::Widget near);
  // Page Up and Page Down (with Shift, the geography tree's way up). Each says where it led, or why it could not.
  void up(bool geography = false);
  void down();
  // Where a place's county is read from: a barony's province, a county's capital barony's; 0 for anything else.
  int county_province(const core::map::Place& p);
  // A barony's page gets its county holder's link and click from the county's own tooltip.
  void lend_holder(const core::map::Place& p, const std::string& tip, core::TooltipDoc& doc, game::Widget near);
  // To the player's capital barony (Shift+S).
  void to_capital();
  // Focus came into the stop: the camera goes to where you stand.
  void entered();
  // Focus goes to where you stand (a pick that has just begun: the planner's page that picks a place).
  void focus_here();
  // Forget where you were (the game was left).
  void reset();
  // The selected armies are ordered to march to where you stand (Enter on "March here"): `append` a waypoint after
  // their path (Shift+Enter), `gather` unless Ctrl+Enter. Says whether any took it.
  void order(bool append, bool gather);
  // Whether focus is on "March here".
  bool on_march() const;
  // The title pick's row (Grant Titles, Revoke Title): picks or unpicks the title where you stand, and says what the
  // game says of it then.
  void pick_title();
  // The activity planner's row (a feast's or a pilgrimage's place): picks the place where you stand, as a click on
  // the map does, and says its name; else why not.
  void pick_place();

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
  core::ControlId march_id() const;
  // A barony's province, or a province's own; 0 for anything else.
  int province_of(const core::map::Place& p);
  // Where a title pick reads the game's tooltip for the place: a barony's province, a county's capital barony's; 0
  // for anything else (a title pick takes counties and their baronies).
  int pick_province(const core::map::Place& p);
  // The game's readout there, kept two seconds: the march (it finds a path each time it is asked), or during a title
  // pick the pick's tooltip.
  std::string readout(int province);
  // A new selection of armies takes the view to where the first stands.
  void follow_selection();

  // The player's capital barony, asked again once per recording generation (game/record.h), so a snapshot holds it.
  uint32_t capital();
  // The game's map with the sea regions (built when first needed in a game, and for each recording).
  game::map::Source source();

  core::Screen& screen_;
  std::string prefix_;
  std::optional<core::map::Place> own_;     // a pick's place
  std::optional<core::map::Place>& here_;   // free browsing's place (map_view::place), or own_
  bool free_ = true;
  std::string context_;
  // A place's tooltip lines that are items of a layout (the holder, terrain, prosperity, winter), and the rest.
  struct Sorted {
    std::map<core::map_fields::Field, std::string> lines;
    std::string rest;
  };
  Sorted sorted(const core::map::Place& p);
  // The row's words before its position: the name, then the layout's items the place has.
  std::string row_text(const core::map::Place& p, const core::map::Neighbour* n);
  bool picking_ = false;                    // a title pick runs (asked as the rows are built)
  struct Picks { std::vector<uint32_t> titles; } picks_;   // its window's list, as the rows were built
  bool placing_ = false;                    // the activity planner picks a place (asked as the rows are built)
  std::vector<uint32_t> offered_;           // the places its pins show, as the rows were built
  bool was_in_ = false;
  std::map<core::map::Place, core::map::Place> came_up_from_;   // a place -> the child Page Up left
  uint32_t capital_ = core::map::kNoTitle;
  int capital_generation_ = -1;
  core::map::RegionTree seas_, world_;
  int regions_generation_ = -1;
  std::map<core::map::Place, core::map::Place> came_down_from_;   // a place -> the one PageDown or Enter came from
  Lists lists_;
  struct Tip { std::string text; double at; int generation; };
  std::map<core::map::Place, Tip> tips_;
  std::vector<uint32_t> units_;   // the selected units as last seen
  struct Readout { int province = 0; std::string text; double at = -1; int generation = -1; } readout_;
};

namespace map_view {
// Page Up and Page Down, answered by the screen that has focus (the hub, in its Map stop): "map.up", "map.down".
void register_keys(core::InputManager& m);
inline constexpr std::string_view kUp = "map.up";
inline constexpr std::string_view kDown = "map.down";
inline constexpr std::string_view kUpGeography = "map.up_geography";
inline constexpr std::string_view kDownGeography = "map.down_geography";
inline constexpr std::string_view kWaypoint = "map.waypoint";          // Shift+Enter on March here
inline constexpr std::string_view kNoGathering = "map.no_gathering";   // Ctrl+Enter on March here
inline constexpr std::string_view kCapital = "map.capital";            // Shift+S: to the capital barony
// The geography tree as the mod nests it, for `core map_regions`: every world region with its size.
std::string describe_regions();
// Where free browsing stands ("t123", "p45"; empty for nowhere yet), and putting it back: the mod's own state a
// snapshot records, so the replay stands where the game did (app/snapshot.h).
std::string place();
void restore(const std::string& key);
}  // namespace map_view

}  // namespace ck3::app
