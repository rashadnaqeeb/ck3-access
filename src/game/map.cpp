#include "game/map.h"

#include <algorithm>
#include <cstring>

#include "game/binding.h"
#include "game/record.h"
#include "game/text.h"

namespace ck3::game::map {
namespace {

using core::map::kNoTitle;
namespace cm = core::map;

template <class T>
T at(const void* base, size_t offset) {
  T v{};
  if (base) std::memcpy(&v, static_cast<const unsigned char*>(base) + offset, sizeof v);
  return v;
}

bool bound() {
  const binding::Table& t = binding::table();
  const binding::Layout& a = t.at;
  return t.map_missing.empty() && text::available() && binding::known(a.state_provinces) &&
         binding::known(a.provinces_array) && binding::known(a.province_tag) && binding::known(a.province_template) &&
         binding::known(a.province_barony) && binding::known(a.province_id) && binding::known(a.template_centre) &&
         binding::known(a.template_adjacencies) && a.adjacency_size && binding::known(a.title_id) &&
         binding::known(a.title_tag) && binding::known(a.title_type) && binding::known(a.title_liege) &&
         binding::known(a.title_vassals) && binding::known(a.title_capital) && binding::known(a.title_province) &&
         binding::known(a.database_entries) && a.database_entry_size && a.fixed_one;
}

const void* game_state() {
  const binding::Table& t = binding::table();
  return t.map.game_state ? *t.map.game_state : nullptr;
}

// CProvince* by id, checked by its tag; null for none.
const void* province_ptr(int id) {
  const binding::Layout& a = binding::table().at;
  const void* gs = game_state();
  if (!gs || id < 1) return nullptr;
  const unsigned char* managers = at<const unsigned char*>(gs, a.state_provinces);
  if (!managers) return nullptr;
  const unsigned char* pm = managers + a.provinces_holder_offset;
  if (id >= at<int>(pm, a.provinces_count)) return nullptr;
  const void* const* array = at<const void* const*>(pm, a.provinces_array);
  const void* p = array ? array[id] : nullptr;
  return p && at<uint32_t>(p, a.province_tag) == a.province_tag_value ? p : nullptr;
}

// CLandedTitle* by id, looked up in its database and checked by its id and tag; null for none.
const void* title_ptr(uint32_t id) {
  const binding::Table& t = binding::table();
  const binding::Layout& a = t.at;
  if (id == kNoTitle || !t.map.title_database) return nullptr;
  const void* db = *t.map.title_database;
  if (!db) return nullptr;
  const uint32_t index = id & 0xffffff;
  if (index >= at<uint32_t>(db, a.database_count)) return nullptr;
  const unsigned char* entries = at<const unsigned char*>(db, a.database_entries);
  if (!entries) return nullptr;
  const void* o = at<const void*>(entries + index * a.database_entry_size, a.database_entry_object);
  if (!o || at<uint32_t>(o, a.title_id) != id || at<uint32_t>(o, a.title_tag) != a.title_tag_value) return nullptr;
  return o;
}

int tier_of(const void* title) {
  const binding::Layout& a = binding::table().at;
  return at<int>(at<const void*>(title, a.title_type), a.title_tier);
}

cm::ProvinceFacts province_read(int id) {
  cm::ProvinceFacts f;
  const binding::Layout& a = binding::table().at;
  const void* p = province_ptr(id);
  if (!p) return f;
  const void* tpl = at<const void*>(p, a.province_template);
  if (!tpl) return f;
  f.exists = true;
  const uint32_t barony = at<uint32_t>(p, a.province_barony);
  if (const void* b = title_ptr(barony); b && tier_of(b) == 1) f.barony = barony;
  f.x = at<int>(tpl, a.template_centre);
  f.y = at<int>(tpl, a.template_centre + 4);
  f.lake = at<uint8_t>(tpl, a.template_lake);
  f.impassable = at<uint8_t>(tpl, a.template_impassable);
  f.sea = at<uint8_t>(tpl, a.template_sea);
  f.river = at<uint8_t>(tpl, a.template_river);
  const unsigned char* adj = at<const unsigned char*>(tpl, a.template_adjacencies);
  const int n = at<int>(tpl, a.template_adjacency_count);
  for (int i = 0; adj && i < n && i < 256; ++i) {
    const unsigned char* e = adj + static_cast<size_t>(i) * a.adjacency_size;
    const int type = at<int>(e, a.adjacency_type);
    cm::ProvinceFacts::Adjacent d;
    d.province = at<int>(e, a.adjacency_province);
    d.crossing = type >= 0 && type <= 4 ? static_cast<cm::Crossing>(type) : cm::Crossing::Land;
    d.cost = static_cast<double>(at<int64_t>(e, a.adjacency_cost)) / static_cast<double>(a.fixed_one);
    f.adjacent.push_back(d);
  }
  return f;
}

cm::TitleFacts title_read(uint32_t id) {
  cm::TitleFacts f;
  const binding::Layout& a = binding::table().at;
  const void* t = title_ptr(id);
  if (!t) return f;
  f.exists = true;
  f.tier = tier_of(t);
  const uint32_t liege = at<uint32_t>(t, a.title_liege);
  f.liege = title_ptr(liege) ? liege : kNoTitle;
  const uint32_t* vassals = at<const uint32_t*>(t, a.title_vassals);
  const int n = at<int>(t, a.title_vassal_count);
  for (int i = 0; vassals && i < n && i < 4096; ++i) f.children.push_back(vassals[i]);
  if (f.tier >= 3) {
    const uint32_t capital = at<uint32_t>(t, a.title_capital);
    f.capital = title_ptr(capital) ? capital : kNoTitle;
  }
  if (f.tier == 1) {
    const void* p = at<const void*>(t, a.title_province);
    if (p && at<uint32_t>(p, a.province_tag) == a.province_tag_value) f.province = at<int>(p, a.province_id);
  }
  return f;
}

// CGeographicalRegion* by its place in the database, checked by its tag; null for none.
const void* region_ptr(uint32_t index) {
  const binding::Table& t = binding::table();
  const binding::Layout& a = t.at;
  if (!t.map.region_database || !binding::known(a.regions_array)) return nullptr;
  const void* db = *t.map.region_database;
  if (!db || index >= static_cast<uint32_t>(std::max(0, at<int>(db, a.regions_count)))) return nullptr;
  const void* const* array = at<const void* const*>(db, a.regions_array);
  const void* r = array ? array[index] : nullptr;
  return r && at<uint32_t>(r, a.region_tag) == a.region_tag_value ? r : nullptr;
}

uint32_t region_count_read() {
  const binding::Table& t = binding::table();
  if (!t.map.region_database || !binding::known(t.at.regions_count)) return 0;
  const void* db = *t.map.region_database;
  return db ? static_cast<uint32_t>(std::max(0, at<int>(db, t.at.regions_count))) : 0;
}

cm::RegionFacts region_read(uint32_t index) {
  cm::RegionFacts f;
  const binding::Layout& a = binding::table().at;
  const void* r = region_ptr(index);
  if (!r) return f;
  f.exists = true;
  f.key = binding::live_string(static_cast<const unsigned char*>(r) + a.region_key);
  const int* ids = at<const int*>(r, a.region_provinces);
  const int n = at<int>(r, a.region_province_count);
  for (int i = 0; ids && i < n && i < 20000; ++i) f.provinces.push_back(ids[i]);
  return f;
}

std::vector<int> int_array(const void* array) {
  std::vector<int> out;
  const binding::Layout& a = binding::table().at;
  if (!array || !a.array_count) return out;
  const int* data = at<const int*>(array, 0);
  const int n = at<int>(array, a.array_count);
  for (int i = 0; data && i < n && i < 64; ++i) out.push_back(data[i]);
  return out;
}

std::pair<int, int> centre_read(uint32_t id) {
  const void* t = title_ptr(id);
  if (!t) return {};
  const binding::Pixel c = binding::table().map.dejure_center(t);
  return {c.x, c.y};
}

double fixed(const int64_t* define) {
  return define ? static_cast<double>(*define) / static_cast<double>(binding::table().at.fixed_one) : 0;
}

std::string evaluate(const char* scope, const void* object, const char* expression, bool title) {
  const binding::Map& m = binding::table().map;
  const binding::StringView view{expression, static_cast<int32_t>(std::strlen(expression)), 0, {}};
  return title ? m.localize_title(&view, nullptr, scope, &object) : m.localize_province(&view, nullptr, scope, &object);
}

std::string name_read(const Place& p) {
  if (!bound()) return {};
  text::Locked lock;
  if (p.is_region()) {
    const void* r = region_ptr(p.id);
    return r && binding::table().map.region_name ? binding::table().map.region_name(r) : std::string();
  }
  if (p.is_title()) {
    const void* t = title_ptr(p.id);
    return t ? evaluate("TITLE", t, "[TITLE.GetNameNoTooltip]", true) : std::string();
  }
  const void* pr = province_ptr(static_cast<int>(p.id));
  return pr ? evaluate("PROVINCE", pr, "[PROVINCE.GetNameNoTooltip]", false) : std::string();
}

std::string tooltip_read(const Place& p) {
  if (!bound() || p.is_region()) return {};
  text::Locked lock;
  const binding::Map& m = binding::table().map;
  const void* province = nullptr;
  if (p.is_title()) {
    const void* t = title_ptr(p.id);
    if (!t) return {};
    if (tier_of(t) > 1) return m.title_tooltip(t);
    province = province_ptr(title_read(p.id).province);
  } else {
    province = province_ptr(static_cast<int>(p.id));
  }
  if (!province) return {};
  // as the map's hover asks it, for the plain map (NProvinceInterface's caller passes false, mode == 1, mode != 1)
  return m.province_tooltip(province, false, false, true).text;
}

uint32_t capital_read() {
  if (!bound()) return kNoTitle;
  const binding::Table& t = binding::table();
  text::Locked lock;
  const void* player = t.map.local_player();
  if (!player) return kNoTitle;
  if (t.lists.null_character && player == *static_cast<const void* const*>(t.lists.null_character)) return kNoTitle;
  const int id = t.map.capital_location(player);
  return id > 0 ? province_read(id).barony : kNoTitle;
}

}  // namespace

bool available() { return record::kept("map.available", nullptr, "", bound() && game_state() != nullptr); }

cm::ProvinceFacts Source::province(int id) {
  if (!bound()) return {};
  text::Locked lock;
  return record::kept("map.province", nullptr, std::to_string(id), province_read(id));
}

cm::TitleFacts Source::title(uint32_t id) {
  if (!bound()) return {};
  text::Locked lock;
  return record::kept("map.title", nullptr, std::to_string(id), title_read(id));
}

std::pair<int, int> Source::title_centre(uint32_t id) {
  if (!bound()) return {};
  text::Locked lock;
  return record::kept("map.title_centre", nullptr, std::to_string(id), centre_read(id));
}

uint32_t Source::region_count() {
  if (!bound()) return 0;
  return record::kept("map.region_count", nullptr, "", region_count_read());
}

std::string Source::region_key(uint32_t index) {
  if (!bound()) return {};
  const void* r = region_ptr(index);
  const std::string key = r ? binding::live_string(static_cast<const unsigned char*>(r) + binding::table().at.region_key) : std::string();
  return record::kept("map.region_key", nullptr, std::to_string(index), key);
}

cm::RegionFacts Source::region(uint32_t index) {
  if (!bound()) return {};
  text::Locked lock;
  return record::kept("map.region", nullptr, std::to_string(index), region_read(index));
}

cm::Speeds speeds() {
  cm::Speeds s;
  if (bound()) {
    const binding::Map& m = binding::table().map;
    s = {fixed(m.army_speed), fixed(m.fleet_speed), fixed(m.embark_cost), fixed(m.disembark_cost)};
  }
  return record::kept("map.speeds", nullptr, "", s);
}

uint32_t capital_barony() { return record::kept("map.capital_barony", nullptr, "", capital_read()); }

Place place_of_province(int id) {
  Source source;
  const cm::ProvinceFacts f = source.province(id);
  return f.barony != kNoTitle ? Place::title(f.barony) : Place::province(static_cast<uint32_t>(id));
}

std::string name(const Place& p) { return record::kept("map.name", nullptr, p.key(), name_read(p)); }

std::string tooltip(const Place& p) { return record::kept("map.tooltip", nullptr, p.key(), tooltip_read(p)); }

void show(const Place& p, Source& source) {
  if (!bound()) return;
  const binding::Table& t = binding::table();
  if (!t.toasts.ingame_handler || !binding::known(t.at.handler_camera) || !binding::known(t.at.camera_step)) return;
  void* handler = t.toasts.ingame_handler();
  if (!handler) return;
  void* camera = at<void*>(handler, t.at.handler_camera);
  if (!camera) return;
  text::Locked lock;
  const int tier = core::map::tier(source, p);
  if (tier < 0) return;
  if (p.is_region()) {
    // framed as the game frames a title of the same extent
    const core::map::RegionTree* tree = source.seas && source.seas->has(p.id) ? source.seas : source.world;
    if (!tree) return;
    const int framing = core::map::framing_step(tree->extent(p.id), int_array(t.map.zoom_extents), int_array(t.map.zoom_by_extent));
    const auto [x, y] = tree->centre(p.id);
    const binding::Pixel pixel(x, y);
    t.map.pan_to(handler, &pixel, core::map::zoom_step(tier, framing), true);
    return;
  }
  if (core::map::framed(tier)) {
    const void* title = title_ptr(p.id);
    if (!title) return;
    t.map.pan_to_title(handler, title, true);   // frames the title, zooming to the game's step for it
    const int framing = at<int>(camera, t.at.camera_step);
    const int step = core::map::zoom_step(tier, framing);
    if (step != framing) t.map.zoom_to_step(camera, step);
    return;
  }
  const auto [x, y] = core::map::centre(source, p);
  const binding::Pixel pixel(x, y);
  t.map.pan_to(handler, &pixel, core::map::zoom_step(tier, 0), true);
}

}  // namespace ck3::game::map
