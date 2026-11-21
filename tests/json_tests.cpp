// core/json.h: the compact form, which snapshots of the game's interface are written in.
#include <doctest/doctest.h>
#include <string>
#include "core/json.h"

using namespace ck3::core;

TEST_CASE("JSON on one line: no spaces, the same value read back") {
  Json j;
  std::string error;
  REQUIRE(parse_json(R"({"a": [1, 2.5, true, null], "b": {"c": "line\nbreak \"quoted\""}, "e": []})", j, error));
  const std::string compact = write_json_compact(j);
  CHECK(compact == R"({"a":[1,2.5,true,null],"b":{"c":"line\nbreak \"quoted\""},"e":[]})");
  Json back;
  REQUIRE(parse_json(compact, back, error));
  CHECK(write_json(back) == write_json(j));
}
