#pragma once
// What a place's row on the map says after its name, and in what order: one layout per context the map is opened
// in (the hub's map, the army window, Grant Titles, Revoke Title), each item on or off, chosen and ordered by the
// player in the mod's settings (the user, 2026-11-22). Engine-free: the app reads the items, this only keeps the
// order and the choices, and makes a stored layout whole against the defaults.
#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

#include "core/json.h"
#include "core/settings.h"

namespace ck3::core::map_fields {

// Kept in this order for nothing: the ids, not the numbers, are what is stored.
enum class Field : unsigned char { Holder, Direction, Days, Crossing, Culture, Faith, Garrison, Terrain, Prosperity, Winter };

struct Entry {
  Field field = Field::Holder;
  bool on = true;
  bool operator==(const Entry&) const = default;
};
using Layout = std::vector<Entry>;

// The stored name of a field ("holder"), and back; nullopt for a name this version does not know.
std::string_view id(Field f);
std::optional<Field> from_id(std::string_view id);

// The contexts, in the order the settings list them: "map" (the hub's), "army", "grant_titles", "revoke_title".
const std::vector<std::string_view>& contexts();
// A context's layout before the player has changed it; an unknown context has the map's.
Layout defaults(std::string_view context);

// A stored layout (an array of {"id", "on"}) made whole: the fields in their stored order, a name not known and a
// second mention dropped, and a field it does not name (one added in a later version) put at the end, on or off as
// the defaults have it. Anything not an array is the defaults.
Layout from_json(const Json& stored, std::string_view context);
Json to_json(const Layout& layout);

// Moves the entry at `index` one place earlier (by -1) or later (by +1); false, changing nothing, at an end.
bool move(Layout& layout, std::size_t index, int by);

// A context's layout as one of the mod's settings (core/settings.h), keyed by the context ("map.army" in the file),
// saved as to_json's array and loaded through from_json.
class LayoutSetting : public settings::Setting {
 public:
  LayoutSetting(std::string context, std::string label_key);
  const std::string& context() const { return key(); }
  const Layout& get() const { return value_; }
  void set(Layout layout);
  void reset_to_default() override { set(defaults(context())); }
  std::optional<Json> value() const override { return to_json(value_); }
  void load(const Json& saved) override { value_ = from_json(saved, context()); }

 private:
  Layout value_;
};

}  // namespace ck3::core::map_fields
