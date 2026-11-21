#pragma once
// The game's answers as JSON and back: what game/record.h writes into a snapshot and the replay's stand-in game
// (tests/replay) reads out of it. One file for both directions, so the two cannot disagree.
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/json.h"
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

}  // namespace ck3::game::answers
