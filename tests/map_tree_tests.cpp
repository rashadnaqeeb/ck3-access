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
    prov(9, kNoTitle, 10, -10, {{2, Crossing::Land, 20}, {4, Crossing::Land, 25}});
    provinces_[9].sea = true;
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
  REQUIRE(sea.size() == 2);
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
  REQUIRE(kingdom.size() == 1);
  CHECK(kingdom[0].place == t(201));
  CHECK(kingdom[0].crossing == Crossing::Strait);
  CHECK(neighbours(m, t(100), s).empty());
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
