#include "core/map_tree.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace ck3::core::map {
namespace {

constexpr double kPi = 3.14159265358979323846;
// A title tree is a few levels deep; a chain longer than this is a loop in data that is being changed under us.
constexpr int kMaxDepth = 16;

// How hard a border is to cross, for choosing the easiest of several between two places.
int difficulty(Crossing c) {
  switch (c) {
    case Crossing::Land: return 0;
    case Crossing::River: return 1;
    case Crossing::LargeRiver: return 2;
    case Crossing::Strait: return 3;
    case Crossing::Impassable: return 4;
  }
  return 4;
}

// The place a province stands for: its barony, or itself.
Place place_of(const ProvinceFacts& f, int id) {
  return f.barony != kNoTitle ? Place::title(f.barony) : Place::province(static_cast<uint32_t>(id));
}

void collect(MapSource& map, uint32_t title, std::vector<int>& out, int depth) {
  if (depth > kMaxDepth) return;
  const TitleFacts f = map.title(title);
  if (!f.exists) return;
  if (f.tier == 1) {
    if (f.province > 0) out.push_back(f.province);
    return;
  }
  for (uint32_t c : f.children) collect(map, c, out, depth + 1);
}

bool landed_at(MapSource& map, uint32_t title, int depth) {
  if (depth > kMaxDepth) return false;
  const TitleFacts f = map.title(title);
  if (!f.exists) return false;
  if (f.tier == 1) return true;
  for (uint32_t c : f.children)
    if (landed_at(map, c, depth + 1)) return true;
  return false;
}

// Days for one border between two provinces, as the game's pathfinder counts them (CPathfinder::GetMovementCost):
// land to land the cost over the army's speed, water to water over the fleet's, boarding and landing fixed.
double border_days(const ProvinceFacts& from, const ProvinceFacts& to, double cost, const Speeds& s) {
  if (!from.water() && to.water()) return s.embark;
  if (from.water() && !to.water()) return s.disembark;
  if (from.water()) return s.fleet > 0 ? cost / s.fleet : 0;
  return s.army > 0 ? cost / s.army : 0;
}

}  // namespace

std::string Place::key() const { return (kind == Kind::Title ? "t" : "p") + std::to_string(id); }

double bearing(double dx, double dy) {
  double a = std::atan2(dx, dy);   // 0 north, growing clockwise (east is +x)
  if (a < 0) a += 2 * kPi;
  return a;
}

Compass compass(double dx, double dy) {
  const int sector = static_cast<int>(std::floor(bearing(dx, dy) / (kPi / 4) + 0.5)) % 8;
  return static_cast<Compass>(sector);
}

int tier(MapSource& map, const Place& p) {
  if (!p.is_title()) return map.province(static_cast<int>(p.id)).exists ? 0 : -1;
  const TitleFacts f = map.title(p.id);
  return f.exists ? f.tier : -1;
}

bool exists(MapSource& map, const Place& p) { return tier(map, p) >= 0; }

std::pair<int, int> centre(MapSource& map, const Place& p) {
  if (!p.is_title()) {
    const ProvinceFacts f = map.province(static_cast<int>(p.id));
    return {f.x, f.y};
  }
  return map.title_centre(p.id);
}

std::optional<Place> up(MapSource& map, const Place& p) {
  if (!p.is_title()) return std::nullopt;
  const TitleFacts f = map.title(p.id);
  if (!f.exists || f.liege == kNoTitle || !map.title(f.liege).exists) return std::nullopt;
  return Place::title(f.liege);
}

bool landed(MapSource& map, uint32_t title) { return landed_at(map, title, 0); }

std::optional<Place> child_holding(MapSource& map, const Place& p, uint32_t barony) {
  if (!p.is_title() || barony == kNoTitle) return std::nullopt;
  uint32_t at = barony;
  for (int depth = 0; depth < kMaxDepth && at != kNoTitle; ++depth) {
    const TitleFacts f = map.title(at);
    if (!f.exists) return std::nullopt;
    if (f.liege == p.id) return Place::title(at);
    at = f.liege;
  }
  return std::nullopt;
}

std::vector<Place> children(MapSource& map, const Place& p) {
  std::vector<Place> out;
  if (!p.is_title()) return out;
  const TitleFacts f = map.title(p.id);
  if (!f.exists || f.tier <= 1) return out;
  // the capital child: a county's capital barony is its first vassal; above, the child holding the preferred capital
  std::optional<Place> capital;
  if (f.tier == 2) {
    if (!f.children.empty()) capital = Place::title(f.children.front());
  } else if (f.capital != kNoTitle) {
    if (f.tier == 3) {
      for (uint32_t c : f.children)
        if (c == f.capital) capital = Place::title(c);
    } else {
      // the capital county's ancestor that is our child
      const TitleFacts county = map.title(f.capital);
      if (county.exists && !county.children.empty())
        capital = child_holding(map, p, county.children.front());
    }
  }
  struct Entry { Place place; double bearing; };
  std::vector<Entry> rest;
  const auto [px, py] = map.title_centre(p.id);
  for (uint32_t c : f.children) {
    const Place child = Place::title(c);
    if (capital && child == *capital) continue;
    if (!landed(map, c)) continue;
    const auto [cx, cy] = map.title_centre(c);
    rest.push_back({child, bearing(cx - px, cy - py)});
  }
  std::stable_sort(rest.begin(), rest.end(), [](const Entry& a, const Entry& b) { return a.bearing < b.bearing; });
  if (capital && landed(map, capital->id)) out.push_back(*capital);
  for (const Entry& e : rest) out.push_back(e.place);
  return out;
}

std::optional<Place> down(MapSource& map, const Place& p, std::optional<Place> remembered, uint32_t capital_barony) {
  const std::vector<Place> kids = children(map, p);
  if (kids.empty()) return std::nullopt;
  if (remembered && std::find(kids.begin(), kids.end(), *remembered) != kids.end()) return remembered;
  if (const auto holding = child_holding(map, p, capital_barony))
    if (std::find(kids.begin(), kids.end(), *holding) != kids.end()) return holding;
  return kids.front();
}

std::vector<int> provinces(MapSource& map, const Place& p) {
  std::vector<int> out;
  if (!p.is_title()) {
    if (map.province(static_cast<int>(p.id)).exists) out.push_back(static_cast<int>(p.id));
    return out;
  }
  collect(map, p.id, out, 0);
  return out;
}

std::vector<Neighbour> neighbours(MapSource& map, const Place& p, const Speeds& speeds) {
  std::vector<Neighbour> out;
  const int level = tier(map, p);
  if (level < 0) return out;
  const int at = std::max(level, 1);   // a province with no barony stands at the barony's level
  const std::vector<int> own = provinces(map, p);
  const std::set<int> inside(own.begin(), own.end());

  struct Found {
    Crossing crossing = Crossing::Impassable;
    bool passable = false;
    double days = -1;   // the barony's: the cheapest border
    bool water = false;
  };
  std::map<Place, Found> found;
  for (int id : own) {
    const ProvinceFacts from = map.province(id);
    for (const ProvinceFacts::Adjacent& a : from.adjacent) {
      if (inside.count(a.province)) continue;
      const ProvinceFacts to = map.province(a.province);
      if (!to.exists) continue;
      Place target = place_of(to, a.province);
      if (target.is_title()) {
        // up to the level we stand at; a chain that stops below it stands for itself
        uint32_t t = target.id;
        for (int depth = 0; depth < kMaxDepth; ++depth) {
          const TitleFacts tf = map.title(t);
          if (!tf.exists || tf.tier >= at || tf.liege == kNoTitle || !map.title(tf.liege).exists) break;
          t = tf.liege;
        }
        target = Place::title(t);
      } else if (at > 3) {
        continue;   // seas and wastelands are listed up to the duchy
      }
      if (target == p) continue;
      Found& f = found[target];
      if (difficulty(a.crossing) < difficulty(f.crossing)) f.crossing = a.crossing;
      // a lake is no one's way: neither land nor navigable water
      const bool passable = a.crossing != Crossing::Impassable && !to.impassable && !to.lake;
      f.water = to.water();
      if (passable) {
        f.passable = true;
        if (at == 1) {
          const double d = border_days(from, to, a.cost, speeds);
          if (f.days < 0 || d < f.days) f.days = d;
        }
      }
    }
  }
  const auto [px, py] = centre(map, p);
  const bool from_water = !p.is_title() && map.province(static_cast<int>(p.id)).water();
  for (const auto& [place, f] : found) {
    Neighbour n;
    n.place = place;
    n.crossing = f.crossing;
    n.impassable = !f.passable;
    const auto [nx, ny] = centre(map, place);
    n.bearing = bearing(nx - px, ny - py);
    n.direction = compass(nx - px, ny - py);
    if (n.impassable) {
      n.days = 0;
    } else if (at == 1) {
      n.days = f.days;
    } else if (f.water && !from_water) {
      n.days = speeds.embark;
    } else {
      const double distance = std::hypot(nx - px, ny - py);
      n.days = speeds.army > 0 ? distance / speeds.army : 0;
    }
    out.push_back(n);
  }
  std::stable_sort(out.begin(), out.end(), [](const Neighbour& a, const Neighbour& b) { return a.bearing < b.bearing; });
  return out;
}

bool framed(int tier) { return tier >= 4; }

int zoom_step(int tier, int framing) {
  switch (tier) {
    case 1: return 0;
    case 2: return 4;
    case 3: return 6;
    case 4: return std::clamp(framing, 9, 20);
    case 5:
    case 6: return std::clamp(framing, 15, 20);
    default: return 4;   // a province with no barony: as a county
  }
}

}  // namespace ck3::core::map
