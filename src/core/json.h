#pragma once
// JSON, enough for the launcher's files (dlc_load.json, the launcher's settings, the playsets file) and the mod's
// own snapshots of the game's interface (app/snapshot.h, tests/replay). Engine-free.
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ck3::core {

struct Json {
  enum class Type { Null, Bool, Number, String, Array, Object };
  Type type = Type::Null;
  bool boolean = false;
  double number = 0;
  std::string string;
  std::vector<Json> array;
  std::vector<std::pair<std::string, Json>> object;  // in file order

  static Json make_string(std::string s);
  static Json make_array();
  static Json make_object();
  const Json* get(std::string_view key) const;  // object member, or null
  // The member's text when it is a string, else `fallback`.
  std::string get_string(std::string_view key, std::string fallback = {}) const;
  void set(std::string key, Json value);  // object: replaces a member of that name or appends one
};
bool parse_json(std::string_view text, Json& out, std::string& error);
// Indented by two spaces, UTF-8 written as is, control characters escaped.
std::string write_json(const Json& value);
// On one line, no spaces: for a large file no person reads whole (a snapshot of the game's interface).
std::string write_json_compact(const Json& value);
// `s` without a leading UTF-8 byte-order mark.
std::string_view strip_bom(std::string_view s);

}  // namespace ck3::core
