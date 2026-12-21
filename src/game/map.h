#pragma once
// The map as the game keeps it, for the title-tree view (core/map_tree.h decides what to do with it): provinces with
// their borders, the de jure tree, names and the game's own tooltips, the player's capital, and the camera.
// docs/game-facts.md, "The map's tree for the title-tree view". Everything but the camera reads the simulation, so
// it is read under the game-state lock (game/text.h's Locked), on the main thread; nothing is kept between calls:
// a place is an identity, looked up again each time.
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "core/map_tree.h"

namespace ck3::game::map {

using core::map::Place;

// Whether this build's binding has the map (and a game is being played: there is a game state).
bool available();

// The game's map behind core::map::MapSource. Each answer is read when asked, under the lock the caller holds (it
// takes it itself for each answer when the caller does not).
class Source : public core::map::MapSource {
 public:
  core::map::ProvinceFacts province(int id) override;
  core::map::TitleFacts title(uint32_t id) override;
  std::pair<int, int> title_centre(uint32_t id) override;
  uint32_t region_count() override;
  std::string region_key(uint32_t index) override;
  core::map::RegionFacts region(uint32_t index) override;
};

// The game's movement defines: an army at 100%, a fleet, boarding and landing.
core::map::Speeds speeds();
// The barony of the player's realm capital; kNoTitle when there is none.
uint32_t capital_barony();
// The place a province stands for: its barony, or itself.
Place place_of_province(int id);
// The game's name for the place ("Earldom of Thomond", "Galway Bay", "the Irish Sea"); a region the game has no
// name for comes back as its key.
std::string name(const Place& p);
// The culture and rite of a barony's county, as the game names them ("Irish", "Insularism": what the Cultures and
// Faiths map modes show first). Ask only of a barony's province.
std::string county_culture(int province);
std::string county_rite(int province);
// The province's terrain, as the game names it ("Wetlands", "Coastal Sea"): the line of its hover that says it.
std::string terrain(int province);
// The garrison of a barony's holding, now and at most; {-1, -1} where it has none (an empty holding).
std::pair<int, int> garrison(int province);
// The game's own tooltip for it, as formatted text (core/game_text.h makes it speakable): a title's de jure tooltip
// above the barony, the province's hover tooltip for a barony and a province with no barony; nothing for a region.
// CALLS THE ENGINE; a title's posts a recalculation of its holder's succession (as a hover does): once per key.
std::string tooltip(const Place& p);
// The camera glides to the place, at the zoom its level wants (core::map::zoom_step); a region is framed as the game
// frames a title of its extent. `source` carries the region trees, for a region's middle and extent. CALLS THE ENGINE.
void show(const Place& p, Source& source);

// ---- the selected armies and their orders (OnRightMouseUp's way) ----
// The units the player has selected on the plain map, by id; empty for none, or while a pick has the map.
std::vector<uint32_t> selected_units();
// How fast a unit moves where it stands now (its land and water speed, with its modifiers; boarding and landing the
// defines'). The defines' for a unit that is not there.
core::map::Speeds unit_speeds(uint32_t unit);
// The province a unit stands in; 0 for none.
int unit_province(uint32_t unit);
// The game's own readout of marching the selected units to the province, as its hover shows it (the predicted
// arrival, the advantage, supply, boarding): formatted text. Empty for none. CALLS THE ENGINE.
std::string movement_readout(int province);
// The selected units are ordered to march there, as a right-click orders them: `append` a waypoint after their
// path (the game's Shift), `gather` waits for the armies to arrive together (no Ctrl). Plays the game's order sound.
// Posts the session's command, as the click does. Returns how many units took the order. CALLS THE ENGINE.
int order_move(int province, bool append, bool gather);

// ---- the title picks: Grant Titles and Revoke Title, whose map picks titles by a click ----
enum class TitlePick { None, Grant, Revoke };
// The title pick running now (the game's GUI mode, with its window there); None for none.
TitlePick title_pick();
// The pick window's own tooltip for a province, as its map's hover shows it (the realm and domain, the de jure
// title, then "You can grant the Earldom of Ennis" with its click hint, "You are granting it", or why not):
// formatted text; empty where it says nothing. CALLS THE ENGINE.
std::string title_pick_tooltip(int province);
// The titles in the pick window's list, in its order (those it offers, pickable or not).
std::vector<uint32_t> title_pick_titles();
// Picks the title in the window's list, or unpicks it when picked, as a click on the map does: a barony picks its
// county; a title the list does not hold is left alone. CALLS THE ENGINE.
void title_pick_select(uint32_t title);

// ---- the activity planner's destination: a feast's or a pilgrimage's place, picked by a click on the map ----
// Whether the planner is picking a place now (its view there, its GUI mode on, a phase being edited).
bool activity_pick();
// The planner's own tooltip for a province, as its pins and the map's hover show it (what the place offers, or why
// it cannot be picked): formatted text; empty where it says nothing. CALLS THE ENGINE.
std::string activity_pick_tooltip(int province);
// The places the planner's pins show (the best few by the game's own score; any valid place can be picked).
std::vector<uint32_t> activity_pick_offered();
// Picks the province as a click on the map does, when the planner allows it: true when it was picked. CALLS THE
// ENGINE.
bool activity_pick_select(int province);

}  // namespace ck3::game::map
