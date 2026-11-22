// core/map_fields.h: the map rows' layouts, stored and made whole.
#include <doctest/doctest.h>

#include <algorithm>

#include "core/map_fields.h"

using namespace ck3::core;
using namespace ck3::core::map_fields;

namespace {
Json parsed(std::string_view text) {
  Json out;
  std::string error;
  REQUIRE(parse_json(text, out, error));
  return out;
}
}  // namespace

TEST_CASE("map fields: ids round-trip, the defaults put the way before the people") {
  for (const Entry& e : defaults("map")) CHECK(from_id(id(e.field)) == e.field);
  CHECK(!from_id("development"));
  const Layout map = defaults("map");
  CHECK(map.front().field == Field::Holder);
  CHECK(map[1].field == Field::Direction);
  const auto garrison = std::find_if(map.begin(), map.end(), [](const Entry& e) { return e.field == Field::Garrison; });
  REQUIRE(garrison != map.end());
  CHECK(!garrison->on);                                   // the garrison is the army's
  CHECK(defaults("army")[1] == Entry{Field::Garrison, true});
  CHECK(defaults("nowhere") == map);
}

TEST_CASE("map fields: a stored layout is kept, and made whole against the defaults") {
  const Layout l = from_json(parsed(R"([{"id":"culture","on":true},{"id":"holder","on":false},{"id":"culture"},
                                        {"id":"development","on":true},{"id":"days"}])"),
                             "map");
  CHECK(l.size() == defaults("map").size());
  CHECK(l[0] == Entry{Field::Culture, true});
  CHECK(l[1] == Entry{Field::Holder, false});             // kept off
  CHECK(l[2] == Entry{Field::Days, true});                 // "on" missing: on
  CHECK(l[3] == Entry{Field::Direction, true});           // not stored: at the end, in the defaults' order
  CHECK(l[4] == Entry{Field::Crossing, true});
  CHECK(l[6] == Entry{Field::Garrison, false});           // as the defaults have it
  CHECK(from_json(parsed(R"({"id":"holder"})"), "army") == defaults("army"));   // not an array: the defaults
  CHECK(from_json(to_json(l), "map") == l);
}

TEST_CASE("map fields: moving stops at the ends") {
  Layout l = defaults("map");
  CHECK(!move(l, 0, -1));
  CHECK(move(l, 0, 1));
  CHECK(l[1].field == Field::Holder);
  CHECK(!move(l, l.size() - 1, 1));
  CHECK(!move(l, l.size(), -1));
  CHECK(move(l, 1, -1));
  CHECK(l == defaults("map"));
}
