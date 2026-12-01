#pragma once
// The game's answers as JSON and back: what game/record.h writes into a snapshot and the replay's stand-in game
// (tests/replay) reads out of it. One file for both directions, so the two cannot disagree.
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/json.h"
#include "core/map_tree.h"
#include "game/character_list.h"
#include "game/gui.h"
#include "game/rules.h"

namespace ck3::game::answers {

inline core::Json number(double v) {
  core::Json j;
  j.type = core::Json::Type::Number;
  j.number = v;
  return j;
}
inline core::Json boolean(bool v) {
  core::Json j;
  j.type = core::Json::Type::Bool;
  j.boolean = v;
  return j;
}
inline double number_of(const core::Json* j, double fallback = 0) {
  return j && j->type == core::Json::Type::Number ? j->number : fallback;
}
inline bool bool_of(const core::Json* j, bool fallback = false) {
  return j && j->type == core::Json::Type::Bool ? j->boolean : fallback;
}
inline std::string string_of(const core::Json* j) {
  return j && j->type == core::Json::Type::String ? j->string : std::string();
}

// ---- to JSON ----
inline core::Json to_json(const std::string& v) { return core::Json::make_string(v); }
inline core::Json to_json(bool v) { return boolean(v); }
inline core::Json to_json(int v) { return number(v); }
inline core::Json to_json(const std::optional<bool>& v) { return v ? boolean(*v) : core::Json{}; }
inline core::Json to_json(const std::optional<int>& v) { return v ? number(*v) : core::Json{}; }
inline core::Json to_json(const std::optional<std::string>& v) { return v ? core::Json::make_string(*v) : core::Json{}; }
inline core::Json to_json(const std::vector<std::string>& v) {
  core::Json j = core::Json::make_array();
  for (const std::string& s : v) j.array.push_back(core::Json::make_string(s));
  return j;
}
inline core::Json to_json(const TooltipText& v) {
  core::Json j = core::Json::make_object();
  j.object.emplace_back("text", core::Json::make_string(v.text));
  core::Json links = core::Json::make_array();
  for (const auto& [key, text] : v.format_links) {
    core::Json pair = core::Json::make_array();
    pair.array.push_back(core::Json::make_string(key));
    pair.array.push_back(core::Json::make_string(text));
    links.array.push_back(std::move(pair));
  }
  j.object.emplace_back("format_links", std::move(links));
  return j;
}
inline core::Json to_json(const std::vector<rules::Rule>& v) {
  core::Json j = core::Json::make_array();
  for (const rules::Rule& r : v) {
    core::Json o = core::Json::make_object();
    o.object.emplace_back("key", core::Json::make_string(r.key));
    o.object.emplace_back("name", core::Json::make_string(r.name));
    o.object.emplace_back("setting", core::Json::make_string(r.setting));
    o.object.emplace_back("description", core::Json::make_string(r.description));
    o.object.emplace_back("chosen", number(r.chosen));
    o.object.emplace_back("options", number(r.options));
    o.object.emplace_back("blocks_achievements", boolean(r.blocks_achievements));
    j.array.push_back(std::move(o));
  }
  return j;
}
inline core::Json to_json(const std::vector<rules::Option>& v) {
  core::Json j = core::Json::make_array();
  for (const rules::Option& r : v) {
    core::Json o = core::Json::make_object();
    o.object.emplace_back("name", core::Json::make_string(r.name));
    o.object.emplace_back("description", core::Json::make_string(r.description));
    o.object.emplace_back("blocks_achievements", boolean(r.blocks_achievements));
    j.array.push_back(std::move(o));
  }
  return j;
}
inline core::Json to_json(const std::vector<character_list::Entry>& v) {
  core::Json j = core::Json::make_array();
  for (const character_list::Entry& e : v) {
    core::Json pair = core::Json::make_array();
    pair.array.push_back(number(e.id));
    pair.array.push_back(number(e.index));
    j.array.push_back(std::move(pair));
  }
  return j;
}

inline core::Json to_json(std::uint32_t v) { return number(v); }
inline core::Json to_json(const std::vector<std::uint32_t>& v) {
  core::Json j = core::Json::make_array();
  for (std::uint32_t x : v) j.array.push_back(number(x));
  return j;
}
inline core::Json to_json(const std::pair<int, int>& v) {
  core::Json j = core::Json::make_array();
  j.array.push_back(number(v.first));
  j.array.push_back(number(v.second));
  return j;
}
inline core::Json to_json(const core::map::Speeds& v) {
  core::Json j = core::Json::make_array();
  for (double d : {v.army, v.fleet, v.embark, v.disembark}) j.array.push_back(number(d));
  return j;
}
// A province: [exists, barony, x, y, flags (1 sea, 2 river, 4 lake, 8 impassable), [[id, crossing, cost]...]]
inline core::Json to_json(const core::map::ProvinceFacts& v) {
  core::Json j = core::Json::make_array();
  j.array.push_back(boolean(v.exists));
  j.array.push_back(number(v.barony));
  j.array.push_back(number(v.x));
  j.array.push_back(number(v.y));
  j.array.push_back(number((v.sea ? 1 : 0) | (v.river ? 2 : 0) | (v.lake ? 4 : 0) | (v.impassable ? 8 : 0)));
  core::Json adjacent = core::Json::make_array();
  for (const auto& a : v.adjacent) {
    core::Json e = core::Json::make_array();
    e.array.push_back(number(a.province));
    e.array.push_back(number(static_cast<int>(a.crossing)));
    e.array.push_back(number(a.cost));
    adjacent.array.push_back(std::move(e));
  }
  j.array.push_back(std::move(adjacent));
  return j;
}
// A title: [exists, tier, liege, [children], capital, province]
inline core::Json to_json(const core::map::TitleFacts& v) {
  core::Json j = core::Json::make_array();
  j.array.push_back(boolean(v.exists));
  j.array.push_back(number(v.tier));
  j.array.push_back(number(v.liege));
  core::Json children = core::Json::make_array();
  for (std::uint32_t c : v.children) children.array.push_back(number(c));
  j.array.push_back(std::move(children));
  j.array.push_back(number(v.capital));
  j.array.push_back(number(v.province));
  return j;
}
// A region: [exists, key, [provinces]]
inline core::Json to_json(const core::map::RegionFacts& v) {
  core::Json j = core::Json::make_array();
  j.array.push_back(boolean(v.exists));
  j.array.push_back(core::Json::make_string(v.key));
  core::Json ids = core::Json::make_array();
  for (int p : v.provinces) ids.array.push_back(number(p));
  j.array.push_back(std::move(ids));
  return j;
}

// ---- from JSON (a missing or mistyped value reads as empty) ----
template <class T>
T from_json(const core::Json& j);

template <>
inline std::string from_json<std::string>(const core::Json& j) { return string_of(&j); }
template <>
inline bool from_json<bool>(const core::Json& j) { return bool_of(&j); }
template <>
inline int from_json<int>(const core::Json& j) { return static_cast<int>(number_of(&j)); }
template <>
inline std::optional<bool> from_json<std::optional<bool>>(const core::Json& j) {
  if (j.type != core::Json::Type::Bool) return std::nullopt;
  return j.boolean;
}
template <>
inline std::optional<std::string> from_json<std::optional<std::string>>(const core::Json& j) {
  return j.type == core::Json::Type::String ? std::optional<std::string>(j.string) : std::nullopt;
}
template <>
inline std::optional<int> from_json<std::optional<int>>(const core::Json& j) {
  if (j.type != core::Json::Type::Number) return std::nullopt;
  return static_cast<int>(j.number);
}
template <>
inline std::vector<std::string> from_json<std::vector<std::string>>(const core::Json& j) {
  std::vector<std::string> out;
  for (const core::Json& s : j.array) out.push_back(string_of(&s));
  return out;
}
template <>
inline TooltipText from_json<TooltipText>(const core::Json& j) {
  TooltipText t;
  t.text = string_of(j.get("text"));
  if (const core::Json* links = j.get("format_links"))
    for (const core::Json& pair : links->array)
      if (pair.array.size() == 2) t.format_links.emplace_back(string_of(&pair.array[0]), string_of(&pair.array[1]));
  return t;
}
template <>
inline std::vector<rules::Rule> from_json<std::vector<rules::Rule>>(const core::Json& j) {
  std::vector<rules::Rule> out;
  for (const core::Json& o : j.array) {
    rules::Rule r;
    r.key = string_of(o.get("key"));
    r.name = string_of(o.get("name"));
    r.setting = string_of(o.get("setting"));
    r.description = string_of(o.get("description"));
    r.chosen = static_cast<int>(number_of(o.get("chosen"), -1));
    r.options = static_cast<int>(number_of(o.get("options")));
    r.blocks_achievements = bool_of(o.get("blocks_achievements"));
    out.push_back(std::move(r));
  }
  return out;
}
template <>
inline std::vector<rules::Option> from_json<std::vector<rules::Option>>(const core::Json& j) {
  std::vector<rules::Option> out;
  for (const core::Json& o : j.array)
    out.push_back({string_of(o.get("name")), string_of(o.get("description")), bool_of(o.get("blocks_achievements"))});
  return out;
}
template <>
inline std::vector<character_list::Entry> from_json<std::vector<character_list::Entry>>(const core::Json& j) {
  std::vector<character_list::Entry> out;
  for (const core::Json& pair : j.array)
    if (pair.array.size() == 2)
      out.push_back({static_cast<std::uint32_t>(number_of(&pair.array[0])), static_cast<int>(number_of(&pair.array[1]))});
  return out;
}

template <>
inline std::vector<std::uint32_t> from_json<std::vector<std::uint32_t>>(const core::Json& j) {
  std::vector<std::uint32_t> out;
  for (const core::Json& x : j.array) out.push_back(static_cast<std::uint32_t>(number_of(&x)));
  return out;
}
template <>
inline std::uint32_t from_json<std::uint32_t>(const core::Json& j) {
  return static_cast<std::uint32_t>(number_of(&j, core::map::kNoTitle));
}
template <>
inline std::pair<int, int> from_json<std::pair<int, int>>(const core::Json& j) {
  if (j.array.size() != 2) return {};
  return {static_cast<int>(number_of(&j.array[0])), static_cast<int>(number_of(&j.array[1]))};
}
template <>
inline core::map::Speeds from_json<core::map::Speeds>(const core::Json& j) {
  core::map::Speeds s;
  if (j.array.size() == 4)
    s = {number_of(&j.array[0]), number_of(&j.array[1]), number_of(&j.array[2]), number_of(&j.array[3])};
  return s;
}
template <>
inline core::map::ProvinceFacts from_json<core::map::ProvinceFacts>(const core::Json& j) {
  core::map::ProvinceFacts f;
  if (j.array.size() != 6) return f;
  f.exists = bool_of(&j.array[0]);
  f.barony = static_cast<std::uint32_t>(number_of(&j.array[1], core::map::kNoTitle));
  f.x = static_cast<int>(number_of(&j.array[2]));
  f.y = static_cast<int>(number_of(&j.array[3]));
  const int flags = static_cast<int>(number_of(&j.array[4]));
  f.sea = flags & 1;
  f.river = flags & 2;
  f.lake = flags & 4;
  f.impassable = flags & 8;
  for (const core::Json& e : j.array[5].array)
    if (e.array.size() == 3)
      f.adjacent.push_back({static_cast<int>(number_of(&e.array[0])),
                            static_cast<core::map::Crossing>(static_cast<int>(number_of(&e.array[1]))),
                            number_of(&e.array[2])});
  return f;
}
template <>
inline core::map::TitleFacts from_json<core::map::TitleFacts>(const core::Json& j) {
  core::map::TitleFacts f;
  if (j.array.size() != 6) return f;
  f.exists = bool_of(&j.array[0]);
  f.tier = static_cast<int>(number_of(&j.array[1]));
  f.liege = static_cast<std::uint32_t>(number_of(&j.array[2], core::map::kNoTitle));
  for (const core::Json& c : j.array[3].array) f.children.push_back(static_cast<std::uint32_t>(number_of(&c)));
  f.capital = static_cast<std::uint32_t>(number_of(&j.array[4], core::map::kNoTitle));
  f.province = static_cast<int>(number_of(&j.array[5]));
  return f;
}
template <>
inline core::map::RegionFacts from_json<core::map::RegionFacts>(const core::Json& j) {
  core::map::RegionFacts f;
  if (j.array.size() != 3) return f;
  f.exists = bool_of(&j.array[0]);
  f.key = string_of(&j.array[1]);
  for (const core::Json& p : j.array[2].array) f.provinces.push_back(static_cast<int>(number_of(&p)));
  return f;
}

}  // namespace ck3::game::answers
