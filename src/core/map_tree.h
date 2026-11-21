#pragma once
// The map as a tree of places, for the title-tree view (docs/design-notes.md, "Mode one, the title-tree view"): the
// de jure tree from barony to hegemony, plus the provinces no barony stands on (sea zones, major rivers, lakes,
// wastelands), so the player can always walk across. Engine-free: the game's data comes through a `MapSource`
// (src/game/map.h reads the game; the tests build a small map of their own), asked fresh on every call, and what
// comes back is identities and numbers, never anything of the game's kept.
//
// What is decided here: which places are under a place and in what order (its capital first, then clockwise round
// its centre), which places of the same level border it (from the provinces' own adjacency, so a strait or a river
// on the way is known), each neighbour's compass direction and travel days, where Page Up and Page Down lead, and
// the camera's zoom step for a level.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ck3::core::map {

inline constexpr uint32_t kNoTitle = 0xffffffffu;

// A place to stand: a landed title by its id, or a province with no barony by its province id.
struct Place {
  enum class Kind : uint8_t { Title, Province };
  Kind kind = Kind::Title;
  uint32_t id = kNoTitle;

  static Place title(uint32_t id) { return {Kind::Title, id}; }
  static Place province(uint32_t id) { return {Kind::Province, id}; }
  bool is_title() const { return kind == Kind::Title; }
  bool operator==(const Place& o) const { return kind == o.kind && id == o.id; }
  bool operator!=(const Place& o) const { return !(*this == o); }
  bool operator<(const Place& o) const { return kind != o.kind ? kind < o.kind : id < o.id; }
  // "t123" or "p45": a row's key, and how a recording names the place
  std::string key() const;
};

// The kind of border between two provinces, as the game stores it (EAdjacencyType).
enum class Crossing : uint8_t { Land = 0, Strait = 1, River = 2, LargeRiver = 3, Impassable = 4 };

// What the game says of one province.
struct ProvinceFacts {
  bool exists = false;
  uint32_t barony = kNoTitle;   // the barony title standing on it, if any
  int x = 0, y = 0;             // its centre on the map, y growing northward
  bool sea = false, river = false, lake = false, impassable = false;
  struct Adjacent {
    int province = 0;
    Crossing crossing = Crossing::Land;
    double cost = 0;            // the stored border cost (centre distance over the two terrains' speed)
  };
  std::vector<Adjacent> adjacent;
  // Navigable water: a fleet's way, boarded and left.
  bool water() const { return sea || river; }
};

// What the game says of one landed title.
struct TitleFacts {
  bool exists = false;
  int tier = 0;                 // 1 barony, 2 county, 3 duchy, 4 kingdom, 5 empire, 6 hegemony
  uint32_t liege = kNoTitle;    // de jure
  std::vector<uint32_t> children;   // de jure vassals, as stored ([0] a county's capital barony)
  uint32_t capital = kNoTitle;  // above the county: the preferred capital county
  int province = 0;             // a barony's province
};

class MapSource {
 public:
  virtual ~MapSource() = default;
  virtual ProvinceFacts province(int id) = 0;
  virtual TitleFacts title(uint32_t id) = 0;
  // A title's de jure centre (the mean of its vassals' above the county: asked only where it is needed).
  virtual std::pair<int, int> title_centre(uint32_t id) = 0;
};

// How fast things move, for the days: the game's defines (or a real army's speed).
struct Speeds {
  double army = 3;        // map cost per day on land
  double fleet = 15;      // at sea
  double embark = 30;     // days to board
  double disembark = 10;  // days to land
};

enum class Compass : uint8_t { North, NorthEast, East, SouthEast, South, SouthWest, West, NorthWest };
// The direction of (dx, dy), y northward.
Compass compass(double dx, double dy);
// Clockwise from north, 0 to 2 pi.
double bearing(double dx, double dy);

// 1 barony ... 6 hegemony; 0 for a province with no barony; -1 for a place that is not there.
int tier(MapSource& map, const Place& p);
bool exists(MapSource& map, const Place& p);
// Its centre.
std::pair<int, int> centre(MapSource& map, const Place& p);
// The de jure liege; none at the top and for a province with no barony.
std::optional<Place> up(MapSource& map, const Place& p);
// Whether a title holds land at all (a barony, or anything with a landed title under it); titular ones do not.
bool landed(MapSource& map, uint32_t title);
// The landed titles under it: its capital child first, then clockwise round its centre. Empty for a barony.
std::vector<Place> children(MapSource& map, const Place& p);
// The child that holds `capital_barony` somewhere under it, if one does.
std::optional<Place> child_holding(MapSource& map, const Place& p, uint32_t capital_barony);
// Where Page Down goes: `remembered` when it is still a child, else the child holding the player's capital, else
// the capital child. None for a barony or a province.
std::optional<Place> down(MapSource& map, const Place& p, std::optional<Place> remembered, uint32_t capital_barony);

// The provinces a place covers: a barony's or a province's own, or every barony's under a title.
std::vector<int> provinces(MapSource& map, const Place& p);

struct Neighbour {
  Place place;
  Compass direction = Compass::North;
  Crossing crossing = Crossing::Land;   // the easiest border crossed to reach it
  bool impassable = false;              // no way across (an impassable border or an impassable province)
  double days = 0;                      // at the speeds given; 0 when impassable
  double bearing = 0;
};
// The places of the same level that border `p`, clockwise from north. At the barony (and for a province with no
// barony) the neighbours are the bordering baronies and provinces, the days the game's own border costs. Above,
// the bordering titles of the same tier (a title whose chain stops below that tier stands for itself), centre to
// centre; up to the duchy the water and wastelands that border it are listed as themselves, above it not at all.
// Boarding or landing costs what the game charges.
std::vector<Neighbour> neighbours(MapSource& map, const Place& p, const Speeds& speeds);

// The camera's zoom step for standing on `p` (docs/design-notes.md): the barony 0, a county or a province 4, a
// duchy 6. For a kingdom and above `framing` is the game's own step for the title's extent: a kingdom no closer
// than 9, an empire or hegemony than 15, never the paper map (above 20).
int zoom_step(int tier, int framing);
// Whether the zoom for this tier is the game's own framing of the title.
bool framed(int tier);

}  // namespace ck3::core::map
