// core/map_tree.h against a small map of its own: an empire of two kingdoms, a titular duchy, a river, a strait and a
// sea zone.
#include <doctest/doctest.h>

#include <map>

#include "core/map_tree.h"

using namespace ck3::core::map;

namespace {

// Provinces (centre):          titles:
//   3 (0,10)                     empire 100 > kingdoms 200 (capital county 400), 201
//   |river                       200 > duchies 300 (capital 400), 302 (titular); 201 > duchy 301
//   1 (0,0) - 2 (10,0) =strait= 4 (20,0)     300 > counties 400 (baronies 500 on 1, 501 on 2), 401 (502 on 3)
//              \     /                       301 > county 402 (503 on 4)
//               9 sea (10,-10)
class TestMap : public MapSource {
 public:
  TestMap() {
    prov(1, 500, 0, 0, {{2, Crossing::Land, 30}, {3, Crossing::River, 60}});
    prov(2, 501, 10, 0, {{1, Crossing::Land, 30}, {9, Crossing::Land, 20}, {4, Crossing::Strait, 40}});
    prov(3, 502, 0, 10, {{1, Crossing::River, 60}, {7, Crossing::Land, 10}});
    prov(7, kNoTitle, 0, 20, {{3, Crossing::Land, 10}});
    provinces_[7].lake = true;
    prov(4, 503, 20, 0, {{2, Crossing::Strait, 40}, {9, Crossing::Land, 25}});
    prov(9, kNoTitle, 10, -10, {{2, Crossing::Land, 20}, {4, Crossing::Land, 25}, {8, Crossing::Land, 20}});
    provinces_[9].sea = true;
    prov(8, kNoTitle, 30, -10, {{9, Crossing::Land, 20}});
    provinces_[8].sea = true;
    prov(6, kNoTitle, 25, 5, {{4, Crossing::Land, 5}});   // a major river beside the far county
    provinces_[6].river = true;
    provinces_[4].adjacent.push_back({6, Crossing::Land, 5});
    regions_ = {{true, "sea_inner", {9}}, {true, "world_somewhere", {1, 2}}, {true, "sea_outer", {8, 9}},
                {true, "world_top", {1, 2, 3, 4}}, {true, "world_east", {4}}};
    title(500, 1, 0, 0, 400, {}, kNoTitle, 1);
    title(501, 1, 10, 0, 400, {}, kNoTitle, 2);
    title(502, 1, 0, 10, 401, {}, kNoTitle, 3);
    title(503, 1, 20, 0, 402, {}, kNoTitle, 4);
    title(400, 2, 0, 0, 300, {500, 501});
    title(401, 2, 0, 10, 300, {502});
    title(402, 2, 20, 0, 301, {503});
    title(300, 3, 0, 5, 200, {401, 400}, 400);
    title(302, 3, 50, 50, 200, {});
    title(301, 3, 20, 0, 201, {402}, 402);
    title(200, 4, 0, 5, 100, {302, 300}, 400);
    title(201, 4, 20, 0, 100, {301}, 402);
    title(100, 5, 10, 2, kNoTitle, {201, 200}, 400);
  }
  ProvinceFacts province(int id) override {
    const auto it = provinces_.find(id);
    return it == provinces_.end() ? ProvinceFacts{} : it->second;
  }
  TitleFacts title(uint32_t id) override {
    const auto it = titles_.find(id);
    return it == titles_.end() ? TitleFacts{} : it->second;
  }
  uint32_t region_count() override { return static_cast<uint32_t>(regions_.size()); }
  std::string region_key(uint32_t i) override { return i < regions_.size() ? regions_[i].key : std::string(); }
  RegionFacts region(uint32_t i) override { return i < regions_.size() ? regions_[i] : RegionFacts{}; }
  std::pair<int, int> title_centre(uint32_t id) override {
    const auto it = centres_.find(id);
    return it == centres_.end() ? std::pair<int, int>{} : it->second;
  }

 private:
  void prov(int id, uint32_t barony, int x, int y, std::vector<ProvinceFacts::Adjacent> adjacent) {
    ProvinceFacts f;
    f.exists = true;
    f.barony = barony;
    f.x = x;
    f.y = y;
    f.adjacent = std::move(adjacent);
    provinces_[id] = f;
  }
  void title(uint32_t id, int tier, int x, int y, uint32_t liege, std::vector<uint32_t> children,
             uint32_t capital = kNoTitle, int province = 0) {
    TitleFacts f;
    f.exists = true;
    f.tier = tier;
    centres_[id] = {x, y};
    f.liege = liege;
    f.children = std::move(children);
    f.capital = capital;
    f.province = province;
    titles_[id] = f;
  }
  std::map<int, ProvinceFacts> provinces_;
  std::map<uint32_t, TitleFacts> titles_;
  std::map<uint32_t, std::pair<int, int>> centres_;
  std::vector<RegionFacts> regions_;
};

Place t(uint32_t id) { return Place::title(id); }

}  // namespace

TEST_CASE("compass points, y northward, clockwise from north") {
  CHECK(compass(0, 1) == Compass::North);
  CHECK(compass(1, 1) == Compass::NorthEast);
  CHECK(compass(1, 0) == Compass::East);
  CHECK(compass(1, -1) == Compass::SouthEast);
  CHECK(compass(0, -1) == Compass::South);
  CHECK(compass(-1, 0) == Compass::West);
  CHECK(compass(-1, 1) == Compass::NorthWest);
  CHECK(compass(-0.1, 1) == Compass::North);
  CHECK(bearing(0, 1) < bearing(1, 0));
}

TEST_CASE("tiers, lieges and the top") {
  TestMap m;
  CHECK(tier(m, t(500)) == 1);
  CHECK(tier(m, Place::province(9)) == 0);
  CHECK(tier(m, t(999)) == -1);
  CHECK(up(m, t(500)) == t(400));
  CHECK(up(m, t(200)) == t(100));
  CHECK_FALSE(up(m, t(100)));
  CHECK_FALSE(up(m, Place::province(9)));
}

TEST_CASE("children: the capital first, then clockwise; titular ones left out") {
  TestMap m;
  CHECK(children(m, t(400)) == std::vector<Place>{t(500), t(501)});
  CHECK(children(m, t(300)) == std::vector<Place>{t(400), t(401)});
  CHECK(children(m, t(200)) == std::vector<Place>{t(300)});   // 302 holds no land
  CHECK(children(m, t(100)) == std::vector<Place>{t(200), t(201)});
  CHECK(children(m, t(500)).empty());
  CHECK_FALSE(landed(m, 302));
  CHECK(provinces(m, t(300)) == std::vector<int>{3, 1, 2});
}

TEST_CASE("Page Down: the remembered child, else the one holding the capital, else the capital child") {
  TestMap m;
  CHECK(down(m, t(300), std::nullopt, 502) == t(401));
  CHECK(down(m, t(300), t(400), 502) == t(400));
  CHECK(down(m, t(300), std::nullopt, kNoTitle) == t(400));
  CHECK(down(m, t(300), t(402), kNoTitle) == t(400));   // remembered but not a child
  CHECK(down(m, t(100), std::nullopt, 503) == t(201));
  CHECK_FALSE(down(m, t(500), std::nullopt, kNoTitle));
}

TEST_CASE("barony neighbours: the game's border costs, boarding and straits") {
  TestMap m;
  const Speeds s;
  const std::vector<Neighbour> a = neighbours(m, t(500), s);
  REQUIRE(a.size() == 2);
  CHECK(a[0].place == t(502));   // north first
  CHECK(a[0].crossing == Crossing::River);
  CHECK(a[0].direction == Compass::North);
  CHECK(a[0].days == doctest::Approx(20));
  CHECK(a[1].place == t(501));
  CHECK(a[1].direction == Compass::East);
  CHECK(a[1].days == doctest::Approx(10));

  const std::vector<Neighbour> b = neighbours(m, t(501), s);
  REQUIRE(b.size() == 3);
  CHECK(b[0].place == t(503));
  CHECK(b[0].crossing == Crossing::Strait);
  CHECK(b[1].place == Place::province(9));
  CHECK(b[1].days == doctest::Approx(30));   // boarding
  CHECK(b[2].place == t(500));
  CHECK(b[2].direction == Compass::West);

  const std::vector<Neighbour> lake = neighbours(m, t(502), s);
  REQUIRE(lake.size() == 2);
  CHECK(lake[0].place == Place::province(7));
  CHECK(lake[0].impassable);

  const std::vector<Neighbour> sea = neighbours(m, Place::province(9), s);
  REQUIRE(sea.size() == 3);
  CHECK(sea[0].days == doctest::Approx(10));   // landing
}

TEST_CASE("neighbours above the barony: the same tier, water up to the duchy") {
  TestMap m;
  const Speeds s;
  const std::vector<Neighbour> county = neighbours(m, t(400), s);
  REQUIRE(county.size() == 3);
  CHECK(county[0].place == t(401));
  CHECK(county[0].crossing == Crossing::River);
  CHECK(county[0].days == doctest::Approx(10.0 / 3));   // centre to centre
  CHECK(county[1].place == t(402));
  CHECK(county[1].crossing == Crossing::Strait);
  CHECK(county[2].place == Place::province(9));

  const std::vector<Neighbour> kingdom = neighbours(m, t(200), s);
  REQUIRE(kingdom.size() == 2);
  CHECK(kingdom[0].place == t(201));
  CHECK(kingdom[0].crossing == Crossing::Strait);
  CHECK(kingdom[1].place == Place::province(9));   // no sea regions built: the zone stands alone
  REQUIRE(neighbours(m, t(100), s).size() == 1);    // the empire: the sea, not the river
  CHECK(neighbours(m, t(402), s).size() == 3);       // the county: the river is a neighbour
}

TEST_CASE("zoom by level") {
  CHECK(zoom_step(1, 4) == 0);
  CHECK(zoom_step(2, 4) == 4);
  CHECK(zoom_step(0, 0) == 4);
  CHECK(zoom_step(3, 5) == 6);
  CHECK(zoom_step(4, 7) == 9);
  CHECK(zoom_step(4, 12) == 12);
  CHECK(zoom_step(5, 13) == 15);
  CHECK(zoom_step(6, 30) == 20);
  CHECK(framed(4));
  CHECK_FALSE(framed(3));
}

TEST_CASE("sea regions: nesting, a zone's Page Up, what borders them") {
  TestMap m;
  RegionTree seas;
  seas.build(m, "sea_");
  m.seas = &seas;
  const Speeds s;
  CHECK(seas.has(0));
  CHECK_FALSE(seas.has(1));   // not a sea region
  CHECK(seas.parent(0) == 2u);
  CHECK_FALSE(seas.parent(2));
  CHECK(seas.leaf_of(9) == 0u);
  CHECK(seas.leaf_of(8) == 2u);
  CHECK(seas.direct_provinces(2) == std::vector<int>{8});
  CHECK(tier(m, Place::region(0)) == 4);
  CHECK(up(m, Place::province(9)) == Place::region(0));
  CHECK(up(m, Place::region(0)) == Place::region(2));
  CHECK_FALSE(up(m, Place::region(2)));
  CHECK(children(m, Place::region(2)) == std::vector<Place>{Place::province(8), Place::region(0)});
  CHECK(down(m, Place::region(2), std::nullopt, kNoTitle) == Place::province(8));

  const std::vector<Neighbour> kingdom = neighbours(m, t(200), s);
  REQUIRE(kingdom.size() == 2);
  CHECK(kingdom[1].place == Place::region(0));
  CHECK(kingdom[1].days == doctest::Approx(30));   // boarding

  const std::vector<Neighbour> inner = neighbours(m, Place::region(0), s);
  REQUIRE(inner.size() == 3);
  CHECK(inner[0].place == t(201));
  CHECK(inner[0].days == doctest::Approx(10));     // landing
  CHECK(inner[1].place == Place::province(8));     // in the region holding this one: the zone itself
  CHECK(inner[1].days == doctest::Approx(20.0 / 15));
  CHECK(inner[2].place == t(200));
}

TEST_CASE("places by key, and the game's framing by extent") {
  CHECK(Place::parse("t12") == Place::title(12));
  CHECK(Place::parse("p7") == Place::province(7));
  CHECK(Place::parse("r3") == Place::region(3));
  CHECK_FALSE(Place::parse("x3"));
  CHECK_FALSE(Place::parse("t"));
  CHECK(Place::region(3).key() == "r3");
  const std::vector<int> extents{2000, 1000, 500, 0};
  const std::vector<int> steps{20, 15, 10, 5};
  CHECK(framing_step(2500, extents, steps) == 20);
  CHECK(framing_step(700, extents, steps) == 10);
  CHECK(framing_step(100, extents, steps) == 5);
  CHECK(framing_step(0, extents, steps) == 20);   // above none: the first, as the game does
}

TEST_CASE("world regions: the geography tree's way up, what is under them, what borders them") {
  TestMap m;
  RegionTree world;
  world.build(m, "world_");
  m.world = &world;
  const Speeds s;
  // 1 world_somewhere {1, 2}, 3 world_top {1, 2, 3, 4}, 4 world_east {4}
  CHECK(world.parent(1) == 3u);
  CHECK(world.parent(4) == 3u);
  CHECK(world.roots() == std::vector<uint32_t>{3});
  CHECK(world.depth(1) == 1);
  CHECK(world.holding(4) == std::vector<uint32_t>{4, 3});
  CHECK(tier(m, Place::region(1)) == 5);
  CHECK(tier(m, Place::region(3)) == 8);
  CHECK(zoom_step(8, 0) == 34);
  CHECK(zoom_step(7, 0) == 25);
  CHECK(up_geography(m, t(300)) == Place::region(3));   // no smaller region holds all of it
  CHECK(up_geography(m, t(301)) == Place::region(4));
  CHECK(up_geography(m, t(401)) == t(300));              // below the duchy, as the de jure tree
  CHECK(up_geography(m, t(100)) == Place::region(3));
  RegionTree part;   // only world_somewhere and world_east: nothing holds all of the duchy 300 (its 3 is in neither)
  part.build(m, "world_", [](const std::string& k) { return k != "world_top"; });
  m.world = &part;
  CHECK(up_geography(m, t(300)) == Place::region(1));   // the region of its capital (Luimneach's 500, on 1)
  m.world = &world;
  CHECK(up(m, Place::region(1)) == Place::region(3));
  CHECK(children(m, Place::region(1)) == std::vector<Place>{t(300)});
  const std::vector<Place> top = children(m, Place::region(3));
  REQUIRE(top.size() == 3);
  CHECK(std::find(top.begin(), top.end(), t(300)) != top.end());   // the duchy of the land in no region under it

  const std::vector<Neighbour> n = neighbours(m, Place::region(1), s);
  REQUIRE(n.size() == 2);
  CHECK(n[0].place == Place::region(4));
  CHECK(n[1].place == Place::province(9));
}

TEST_CASE("the geography tree's way up prefers the region you came from") {
  TestMap m;
  RegionTree world;
  world.build(m, "world_");
  m.world = &world;
  CHECK(up_geography(m, t(301), Place::region(3)) == Place::region(4));   // 3 holds 4: not one of the smallest
}
