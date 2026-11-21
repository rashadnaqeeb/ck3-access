// character_list.h: the data behind a grid that shows a list of characters, through the game binding
// (game/binding.h; probes/grid.cpp was the research).
#include "game/character_list.h"
#include "game/record.h"

#include <cstring>

#include "game/binding.h"
#include "game/text.h"

namespace ck3::game::character_list {
namespace {

const binding::Table& t() { return binding::table(); }

template <class T>
T at(const void* object, size_t offset) {
  T v{};
  std::memcpy(&v, static_cast<const unsigned char*>(object) + offset, sizeof v);
  return v;
}

// The grid's list, as the array of its entries (SCharacterListItem*), when its data model is the one collection
// this reads (checked by its vtable before anything is read through it).
struct Array { const void* const* data = nullptr; int count = 0; const void* self = nullptr; };
std::optional<Array> array_of(Widget grid) {
  if (!available() || !grid || !is_grid(grid)) return std::nullopt;
  const binding::Layout& l = t().at;
  const void* holder = at<const void*>(grid, l.grid_model);
  if (!holder) return std::nullopt;
  const void* model = at<const void*>(holder, 0);
  if (!model || at<const void*>(model, 0) != t().lists.collection_vtable) return std::nullopt;
  const void* array = at<const void*>(model, l.collection_array);
  if (!array) return std::nullopt;
  Array a;
  a.self = array;
  a.data = at<const void* const*>(array, 0);
  a.count = at<int>(array, l.array_count);
  if (a.count < 0 || a.count > 100000 || (a.count > 0 && !a.data)) return std::nullopt;
  return a;
}

const void* item(const Array& a, int i) { return a.data[i]; }

}  // namespace

bool available() {
  const binding::Table& b = t();
  const binding::Layout& l = b.at;
  return b.lists_missing.empty() && b.lists.collection_vtable && b.lists.database && b.lists.is_building &&
         b.lists.opinion && b.lists.has_opinion && b.lists.trait_name && binding::known(l.list_item_traits) && binding::known(l.grid_model) && binding::known(l.collection_array) &&
         binding::known(l.list_item_list) && binding::known(l.list_item_character) &&
         binding::known(l.database_entries) && binding::known(l.database_count) &&
         binding::known(l.database_entry_object) && binding::known(l.character_id) && l.database_entry_size != 0 &&
         l.array_count != 0 && binding::known(l.list_sorted_items) && binding::known(l.list_sort_options) &&
         l.sort_option_size != 0 &&
         text::available();
}

static bool is_character_grid_read(Widget grid) { return array_of(grid).has_value(); }

bool is_character_grid(Widget grid) {
  return record::kept("lists.is_character_grid", grid, "", is_character_grid_read(grid));
}

static std::vector<Entry> entries_read(Widget grid) {
  std::vector<Entry> out;
  const std::optional<Array> a = array_of(grid);
  if (!a || a->count == 0) return out;
  const binding::Layout& l = t().at;
  text::Locked lock;
  const void* list = at<const void*>(item(*a, 0), l.list_item_list);
  if (!list || t().lists.is_building(list)) return out;
  out.reserve(static_cast<size_t>(a->count));
  for (int i = 0; i < a->count; ++i) {
    const void* entry = item(*a, i);
    if (!entry) continue;
    const std::uint32_t id = at<std::uint32_t>(entry, l.list_item_character);
    if (character(id)) out.push_back({id, i});
  }
  return out;
}

std::vector<Entry> entries(Widget grid) {
  return record::kept("lists.entries", grid, "", entries_read(grid));
}

static const void* character_read(std::uint32_t id) {
  if (!available()) return nullptr;
  const binding::Layout& l = t().at;
  const void* db = *t().lists.database;
  if (!db) return nullptr;
  const std::uint32_t slot = id & 0xffffff;
  if (slot >= at<std::uint32_t>(db, l.database_count)) return nullptr;
  const unsigned char* entries = at<const unsigned char*>(db, l.database_entries);
  if (!entries) return nullptr;
  const void* object = at<const void*>(entries + slot * l.database_entry_size, l.database_entry_object);
  if (!object || at<std::uint32_t>(object, l.character_id) != id) return nullptr;
  return object;
}

const void* character(std::uint32_t id) {
  const void* object = character_read(id);
  // The object is what a recording knows the character by: text.evaluate_for is asked about it.
  if (record::on()) record::answer("lists.character", object, std::to_string(id), answers::boolean(object != nullptr));
  return object;
}

static std::optional<int> opinion_read(Widget grid, std::uint32_t id) {
  const std::optional<Array> a = array_of(grid);
  if (!a) return std::nullopt;
  const binding::Layout& l = t().at;
  text::Locked lock;
  for (int i = 0; i < a->count; ++i) {
    const void* entry = item(*a, i);
    if (!entry || at<std::uint32_t>(entry, l.list_item_character) != id) continue;
    if (!t().lists.has_opinion(entry)) return std::nullopt;
    return t().lists.opinion(entry);
  }
  return std::nullopt;
}

std::optional<int> opinion(Widget grid, std::uint32_t id) {
  return record::kept("lists.opinion", grid, std::to_string(id), opinion_read(grid, id));
}

static std::vector<std::string> sort_keys_read(Widget grid) {
  std::vector<std::string> out;
  const std::optional<Array> a = array_of(grid);
  if (!a) return out;
  const binding::Layout& l = t().at;
  // the grid's model holds the list's sorted entries, a member of the list itself
  const unsigned char* list = static_cast<const unsigned char*>(a->self) - l.list_sorted_items;
  const unsigned char* options = list + l.list_sort_options;
  const unsigned char* data = at<const unsigned char*>(options, 0);
  const int n = at<int>(options, l.array_count);
  if (!data || n < 0 || n > 200) return out;
  for (int i = 0; i < n; ++i) out.push_back(binding::live_string(data + static_cast<size_t>(i) * l.sort_option_size));
  return out;
}

std::vector<std::string> sort_keys(Widget grid) {
  return record::kept("lists.sort_keys", grid, "", sort_keys_read(grid));
}

static std::vector<std::string> traits_read(Widget grid, std::uint32_t id) {
  std::vector<std::string> out;
  const std::optional<Array> a = array_of(grid);
  if (!a) return out;
  const binding::Layout& l = t().at;
  text::Locked lock;
  const void* who = character(id);
  if (!who) return out;
  for (int i = 0; i < a->count; ++i) {
    const void* entry = item(*a, i);
    if (!entry || at<std::uint32_t>(entry, l.list_item_character) != id) continue;
    const unsigned char* list = static_cast<const unsigned char*>(entry) + l.list_item_traits;
    const void* const* data = at<const void* const*>(list, 0);
    const int n = at<int>(list, l.array_count);
    if (!data || n < 0 || n > 200) return out;
    for (int k = 0; k < n; ++k)
      if (data[k]) out.push_back(t().lists.trait_name(data[k], who));
    return out;
  }
  return out;
}

std::vector<std::string> traits(Widget grid, std::uint32_t id) {
  return record::kept("lists.traits", grid, std::to_string(id), traits_read(grid, id));
}

}  // namespace ck3::game::character_list
