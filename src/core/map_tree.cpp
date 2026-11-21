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

// Which family a region is of.
const RegionTree* family(MapSource& map, uint32_t region) {
  if (map.seas && map.seas->has(region)) return map.seas;
  if (map.world && map.world->has(region)) return map.world;
  return nullptr;
}

bool is_world(MapSource& map, const Place& p) { return p.is_region() && map.world && map.world->has(p.id); }

}  // namespace

std::string Place::key() const {
  return (kind == Kind::Title ? "t" : kind == Kind::Province ? "p" : "r") + std::to_string(id);
}

std::optional<Place> Place::parse(const std::string& key) {
  if (key.size() < 2 || key.find_first_not_of("0123456789", 1) != std::string::npos) return std::nullopt;
  const uint32_t id = static_cast<uint32_t>(std::stoul(key.substr(1)));
  switch (key[0]) {
    case 't': return Place::title(id);
    case 'p': return Place::province(id);
    case 'r': return Place::region(id);
    default: return std::nullopt;
  }
}

void RegionTree::build(MapSource& map, const std::string& prefix, const std::function<bool(const std::string&)>& keep) {
  nodes_.clear();
  leaf_.clear();
  const uint32_t count = map.region_count();
  for (uint32_t i = 0; i < count; ++i) {
    const std::string key = map.region_key(i);
    if (key.rfind(prefix, 0) != 0 || (keep && !keep(key))) continue;
    RegionFacts f = map.region(i);
    if (!f.exists || f.provinces.empty()) continue;
    std::sort(f.provinces.begin(), f.provinces.end());
    f.provinces.erase(std::unique(f.provinces.begin(), f.provinces.end()), f.provinces.end());
    Node n;
    n.provinces = std::move(f.provinces);
    long long sx = 0, sy = 0;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool first = true;
    for (int p : n.provinces) {
      const ProvinceFacts pf = map.province(p);
      sx += pf.x;
      sy += pf.y;
      if (first || pf.x < x0) x0 = pf.x;
      if (first || pf.y < y0) y0 = pf.y;
      if (first || pf.x > x1) x1 = pf.x;
      if (first || pf.y > y1) y1 = pf.y;
      first = false;
    }
    const long long size = static_cast<long long>(n.provinces.size());
    n.centre = {static_cast<int>(sx / size), static_cast<int>(sy / size)};
    n.extent = std::max(x1 - x0, y1 - y0);
    nodes_.emplace(i, std::move(n));
  }
  // A holds B when A has every province of B and is larger (of two the same, the earlier in the game's list holds).
  auto holds = [this](uint32_t a, uint32_t b) {
    const Node& na = nodes_.at(a);
    const Node& nb = nodes_.at(b);
    if (na.provinces.size() < nb.provinces.size()) return false;
    if (na.provinces.size() == nb.provinces.size() && a > b) return false;
    return std::includes(na.provinces.begin(), na.provinces.end(), nb.provinces.begin(), nb.provinces.end());
  };
  for (auto& [b, nb] : nodes_) {
    std::optional<uint32_t> best;
    for (const auto& [a, na] : nodes_) {
      if (a == b || !holds(a, b)) continue;
      if (!best || na.provinces.size() < nodes_.at(*best).provinces.size()) best = a;
    }
    nb.parent = best;
  }
  for (const auto& [b, nb] : nodes_)
    if (nb.parent) nodes_.at(*nb.parent).children.push_back(b);
  for (const auto& [r, n] : nodes_)
    for (int p : n.provinces) {
      const auto it = leaf_.find(p);
      if (it == leaf_.end() || n.provinces.size() < nodes_.at(it->second).provinces.size()) leaf_[p] = r;
      holding_[p].push_back(r);
    }
  for (auto& [p, rs] : holding_)
    std::stable_sort(rs.begin(), rs.end(), [this](uint32_t a, uint32_t b) {
      return nodes_.at(a).provinces.size() < nodes_.at(b).provinces.size();
    });
}

std::vector<uint32_t> RegionTree::holding(int province) const {
  const auto it = holding_.find(province);
  return it == holding_.end() ? std::vector<uint32_t>{} : it->second;
}

int RegionTree::depth(uint32_t region) const {
  int d = 0;
  for (std::optional<uint32_t> at = parent(region); at && d < kMaxDepth * 4; at = parent(*at)) ++d;
  return d;
}

std::vector<uint32_t> RegionTree::roots() const {
  std::vector<uint32_t> out;
  for (const auto& [r, n] : nodes_)
    if (!n.parent) out.push_back(r);
  return out;
}

std::optional<uint32_t> RegionTree::parent(uint32_t region) const {
  const auto it = nodes_.find(region);
  return it == nodes_.end() ? std::nullopt : it->second.parent;
}

std::vector<uint32_t> RegionTree::child_regions(uint32_t region) const {
  const auto it = nodes_.find(region);
  return it == nodes_.end() ? std::vector<uint32_t>{} : it->second.children;
}

std::vector<int> RegionTree::provinces(uint32_t region) const {
  const auto it = nodes_.find(region);
  return it == nodes_.end() ? std::vector<int>{} : it->second.provinces;
}

std::vector<int> RegionTree::direct_provinces(uint32_t region) const {
  std::vector<int> out;
  const auto it = nodes_.find(region);
  if (it == nodes_.end()) return out;
  std::set<int> under;
  for (uint32_t c : it->second.children)
    for (int p : nodes_.at(c).provinces) under.insert(p);
  for (int p : it->second.provinces)
    if (!under.count(p)) out.push_back(p);
  return out;
}

std::optional<uint32_t> RegionTree::leaf_of(int province) const {
  const auto it = leaf_.find(province);
  return it == leaf_.end() ? std::nullopt : std::optional<uint32_t>(it->second);
}

bool RegionTree::contains(uint32_t outer, uint32_t inner) const {
  std::optional<uint32_t> at = inner;
  for (int depth = 0; at && depth < kMaxDepth * 4; ++depth) {
    if (*at == outer) return true;
    at = parent(*at);
  }
  return false;
}

std::pair<int, int> RegionTree::centre(uint32_t region) const {
  const auto it = nodes_.find(region);
  return it == nodes_.end() ? std::pair<int, int>{} : it->second.centre;
}

int RegionTree::extent(uint32_t region) const {
  const auto it = nodes_.find(region);
  return it == nodes_.end() ? 0 : it->second.extent;
}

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
  if (p.is_region()) {
    if (map.seas && map.seas->has(p.id)) return 4;
    if (!map.world || !map.world->has(p.id)) return -1;
    if (map.world->child_regions(p.id).empty()) return 5;
    return map.world->parent(p.id) ? 7 : 8;
  }
  if (p.is_province()) return map.province(static_cast<int>(p.id)).exists ? 0 : -1;
  const TitleFacts f = map.title(p.id);
  return f.exists ? f.tier : -1;
}

bool exists(MapSource& map, const Place& p) { return tier(map, p) >= 0; }

std::pair<int, int> centre(MapSource& map, const Place& p) {
  if (p.is_region()) {
    const RegionTree* t = family(map, p.id);
    return t ? t->centre(p.id) : std::pair<int, int>{};
  }
  if (p.is_province()) {
    const ProvinceFacts f = map.province(static_cast<int>(p.id));
    return {f.x, f.y};
  }
  return map.title_centre(p.id);
}

std::optional<Place> up(MapSource& map, const Place& p) {
  if (p.is_region()) {
    const RegionTree* t = family(map, p.id);
    const auto parent = t ? t->parent(p.id) : std::nullopt;
    return parent ? std::optional<Place>(Place::region(*parent)) : std::nullopt;
  }
  if (p.is_province()) {
    const auto leaf = map.seas ? map.seas->leaf_of(static_cast<int>(p.id)) : std::nullopt;
    return leaf ? std::optional<Place>(Place::region(*leaf)) : std::nullopt;
  }
  const TitleFacts f = map.title(p.id);
  if (!f.exists || f.liege == kNoTitle || !map.title(f.liege).exists) return std::nullopt;
  return Place::title(f.liege);
}

std::optional<Place> up_geography(MapSource& map, const Place& p, std::optional<Place> preferred) {
  if (!p.is_title() || !map.world) return up(map, p);
  if (tier(map, p) < 3) return up(map, p);
  // the world regions holding every province of it
  const std::vector<int> own = provinces(map, p);
  if (own.empty()) return std::nullopt;
  std::vector<uint32_t> candidates = map.world->holding(own.front());
  for (int province : own) {
    const std::vector<uint32_t> here = map.world->holding(province);
    candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
                                    [&here](uint32_t r) { return std::find(here.begin(), here.end(), r) == here.end(); }),
                     candidates.end());
    if (candidates.empty()) break;
  }
  // the smallest of them: those holding no other
  std::vector<uint32_t> smallest;
  for (uint32_t r : candidates) {
    bool holds_another = false;
    for (uint32_t o : candidates)
      if (o != r && map.world->contains(r, o)) holds_another = true;
    if (!holds_another) smallest.push_back(r);
  }
  if (smallest.empty()) {
    // spread over several (Egypt reaches into the Middle East): the region of its capital
    const TitleFacts f = map.title(p.id);
    const TitleFacts county = map.title(f.capital);
    if (!county.exists || county.children.empty()) return std::nullopt;
    const TitleFacts barony = map.title(county.children.front());
    const auto leaf = barony.province > 0 ? map.world->leaf_of(barony.province) : std::nullopt;
    return leaf ? std::optional<Place>(Place::region(*leaf)) : std::nullopt;
  }
  if (preferred && preferred->is_region())
    for (uint32_t r : smallest)
      if (r == preferred->id) return preferred;
  return Place::region(smallest.front());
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
  if (p.is_region()) {
    // its regions, then the sea zones in none of them (a sea region) or the duchies of its land in none of them (a
    // world region), clockwise round its middle
    const RegionTree* t = family(map, p.id);
    if (!t) return out;
    const bool world = t == map.world;
    struct Entry { Place place; double bearing; };
    std::vector<Entry> all;
    const auto [px, py] = t->centre(p.id);
    for (uint32_t r : t->child_regions(p.id)) {
      const auto [cx, cy] = t->centre(r);
      all.push_back({Place::region(r), bearing(cx - px, cy - py)});
    }
    std::set<uint32_t> duchies;
    for (int z : t->direct_provinces(p.id)) {
      const ProvinceFacts f = map.province(z);
      if (!world) {
        all.push_back({place_of(f, z), bearing(f.x - px, f.y - py)});
        continue;
      }
      if (f.barony == kNoTitle) continue;
      // the barony's duchy (or the top of a chain that stops below one)
      uint32_t d = f.barony;
      for (int depth = 0; depth < kMaxDepth; ++depth) {
        const TitleFacts tf = map.title(d);
        if (!tf.exists || tf.tier >= 3 || tf.liege == kNoTitle || !map.title(tf.liege).exists) break;
        d = tf.liege;
      }
      if (!duchies.insert(d).second) continue;
      const auto [cx, cy] = map.title_centre(d);
      all.push_back({Place::title(d), bearing(cx - px, cy - py)});
    }
    std::stable_sort(all.begin(), all.end(), [](const Entry& a, const Entry& b) { return a.bearing < b.bearing; });
    for (const Entry& e : all) out.push_back(e.place);
    return out;
  }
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
  if (p.is_region()) {
    const RegionTree* t = family(map, p.id);
    return t ? t->provinces(p.id) : out;
  }
  if (p.is_province()) {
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
      if (is_world(map, p) && !to.water()) {
        // a world region borders the world regions as deep as itself (or the deepest there is)
        auto r = map.world->leaf_of(a.province);
        if (!r) continue;
        const int want = map.world->depth(p.id);
        while (map.world->depth(*r) > want) r = map.world->parent(*r);
        if (!r || map.world->contains(*r, p.id) || map.world->contains(p.id, *r)) continue;
        target = Place::region(*r);
      } else if (target.is_title()) {
        // up to the level we stand at; a chain that stops below it stands for itself
        uint32_t t = target.id;
        for (int depth = 0; depth < kMaxDepth; ++depth) {
          const TitleFacts tf = map.title(t);
          if (!tf.exists || tf.tier >= at || tf.liege == kNoTitle || !map.title(tf.liege).exists) break;
          t = tf.liege;
        }
        target = Place::title(t);
      } else if (at > 3) {
        // above the duchy a sea zone is seen as its sea region (one this place is not in); a major river, a lake or
        // a wasteland not at all (they lie inside the land, and the regions of land do not hold them)
        if (!to.sea) continue;
        const auto leaf = map.seas ? map.seas->leaf_of(a.province) : std::nullopt;
        if (leaf && !(p.is_region() && map.seas->has(p.id) && map.seas->contains(*leaf, p.id))) target = Place::region(*leaf);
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
  const bool from_water = (p.is_region() && map.seas && map.seas->has(p.id)) ||
                          (p.is_province() && map.province(static_cast<int>(p.id)).water());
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
    } else if (!f.water && from_water) {
      n.days = speeds.disembark;
    } else {
      const double distance = std::hypot(nx - px, ny - py);
      const double speed = f.water ? speeds.fleet : speeds.army;
      n.days = speed > 0 ? distance / speed : 0;
    }
    out.push_back(n);
  }
  std::stable_sort(out.begin(), out.end(), [](const Neighbour& a, const Neighbour& b) { return a.bearing < b.bearing; });
  return out;
}

bool framed(int tier) { return tier >= 4; }

int framing_step(int extent, const std::vector<int>& extents, const std::vector<int>& steps) {
  std::size_t at = 0;
  for (std::size_t i = 0; i < extents.size(); ++i)
    if (extent > extents[i]) { at = i; break; }
  return at < steps.size() ? steps[at] : 0;
}

int zoom_step(int tier, int framing) {
  switch (tier) {
    case 1: return 0;
    case 2: return 4;
    case 3: return 6;
    case 4: return std::clamp(framing, 9, 20);
    case 5:
    case 6: return std::clamp(framing, 15, 20);
    case 7: return 25;   // a world region of regions: up onto the paper map, the map room rising
    case 8: return 34;   // a continent: the table itself
    default: return 4;   // a province with no barony: as a county
  }
}

}  // namespace ck3::core::map
