#include "core/map_fields.h"

#include <algorithm>
#include <utility>

namespace ck3::core::map_fields {
namespace {

struct Name {
  Field field;
  std::string_view id;
};
constexpr Name kNames[] = {
    {Field::Holder, "holder"},   {Field::Direction, "direction"}, {Field::Days, "days"},
    {Field::Crossing, "crossing"}, {Field::Culture, "culture"},   {Field::Faith, "faith"},
    {Field::Garrison, "garrison"}, {Field::Terrain, "terrain"},   {Field::Prosperity, "prosperity"},
    {Field::Winter, "winter"},
};

bool contains(const Layout& l, Field f) {
  return std::any_of(l.begin(), l.end(), [f](const Entry& e) { return e.field == f; });
}

}  // namespace

std::string_view id(Field f) {
  for (const Name& n : kNames)
    if (n.field == f) return n.id;
  return {};
}

std::optional<Field> from_id(std::string_view s) {
  for (const Name& n : kNames)
    if (n.id == s) return n.field;
  return std::nullopt;
}

const std::vector<std::string_view>& contexts() {
  static const std::vector<std::string_view> all = {"map", "army", "grant_titles", "revoke_title"};
  return all;
}

Layout defaults(std::string_view context) {
  // As the rows read before there were settings (the user, 2026-11-22), with culture and faith after the way there.
  if (context == "army")
    return {{Field::Holder, true},   {Field::Garrison, true}, {Field::Direction, true}, {Field::Days, true},
            {Field::Crossing, true}, {Field::Culture, true},  {Field::Faith, true},     {Field::Terrain, true},
            {Field::Prosperity, true}, {Field::Winter, true}};
  return {{Field::Holder, true},  {Field::Direction, true}, {Field::Days, true},     {Field::Crossing, true},
          {Field::Culture, true}, {Field::Faith, true},     {Field::Garrison, false}, {Field::Terrain, true},
          {Field::Prosperity, true}, {Field::Winter, true}};
}

Layout from_json(const Json& stored, std::string_view context) {
  const Layout base = defaults(context);
  if (stored.type != Json::Type::Array) return base;
  Layout out;
  for (const Json& item : stored.array) {
    if (item.type != Json::Type::Object) continue;
    const std::optional<Field> f = from_id(item.get_string("id"));
    if (!f || contains(out, *f)) continue;
    const Json* on = item.get("on");
    bool fallback = true;   // an item saved without its "on" is as the defaults have it
    for (const Entry& e : base)
      if (e.field == *f) fallback = e.on;
    out.push_back({*f, on && on->type == Json::Type::Bool ? on->boolean : fallback});
  }
  // a field the stored layout never named (one a later version added) goes at the end, as the defaults have it
  for (const Entry& e : base)
    if (!contains(out, e.field)) out.push_back(e);
  return out;
}

Json to_json(const Layout& layout) {
  Json out = Json::make_array();
  for (const Entry& e : layout) {
    Json item = Json::make_object();
    item.set("id", Json::make_string(std::string(id(e.field))));
    Json on;
    on.type = Json::Type::Bool;
    on.boolean = e.on;
    item.set("on", std::move(on));
    out.array.push_back(std::move(item));
  }
  return out;
}

LayoutSetting::LayoutSetting(std::string context, std::string label_key)
    : settings::Setting(std::move(context), std::move(label_key)), value_(defaults(key())) {}

void LayoutSetting::set(Layout layout) {
  if (layout == value_) return;
  value_ = std::move(layout);
  changed();
}

bool move(Layout& layout, std::size_t index, int by) {
  if (index >= layout.size() || (by != -1 && by != 1)) return false;
  if (by < 0 ? index == 0 : index + 1 >= layout.size()) return false;
  const std::size_t other = by < 0 ? index - 1 : index + 1;
  std::swap(layout[index], layout[other]);
  return true;
}

}  // namespace ck3::core::map_fields
