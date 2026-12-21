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

bool orders_bound() {
  const binding::Table& t = binding::table();
  const binding::Layout& a = t.at;
  return bound() && t.orders_missing.empty() && t.toasts.ingame_handler && t.rules.interface &&
         binding::known(a.handler_gui_mode) && binding::known(a.handler_selection) && binding::known(a.selection_items) &&
         a.selection_item_size && binding::known(a.selection_item_unit) && binding::known(a.unit_location) &&
         binding::known(a.handler_movement) && binding::known(a.handler_hovered) && a.array_count;
}

// The in-game handler while the plain map has it (no pick running); null otherwise.
void* plain_map_handler() {
  const binding::Table& t = binding::table();
  void* h = binding::ingame_handler();
  return h && at<int>(h, t.at.handler_gui_mode) == t.at.plain_map_mode ? h : nullptr;
}

std::vector<uint32_t> selected_read(void* h) {
  std::vector<uint32_t> out;
  const binding::Layout& a = binding::table().at;
  const unsigned char* holder = at<const unsigned char*>(h, a.handler_selection);
  if (!holder) return out;
  const unsigned char* array = holder + a.selection_items;
  const unsigned char* items = at<const unsigned char*>(array, 0);
  const int n = at<int>(array, a.array_count);
  for (int i = 0; items && i < n && i < 256; ++i) {
    const unsigned char* item = items + static_cast<size_t>(i) * a.selection_item_size;
    if (at<uint8_t>(item, 0) == 0) out.push_back(at<uint32_t>(item, a.selection_item_unit));   // type 0: a unit
  }
  return out;
}

// CUnit* by id; null for none (the game answers its null unit).
const void* unit_ptr(uint32_t id) {
  const binding::Orders& o = binding::table().orders;
  const void* u = o.unit_lookup(&id);
  return u && (!o.null_unit || u != *o.null_unit) ? u : nullptr;
}

int province_id_of(const void* province) {
  const binding::Layout& a = binding::table().at;
  return province && at<uint32_t>(province, a.province_tag) == a.province_tag_value ? at<int>(province, a.province_id) : 0;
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

namespace {
// One of the game's expressions with a province in scope, under the lock (the caller asks a county's or a holding's
// only of a barony's province: a barony always has both).
std::string county_expression(int province, const char* expression) {
  if (!bound()) return {};
  text::Locked lock;
  const void* pr = province_ptr(province);
  return pr ? evaluate("PROVINCE", pr, expression, false) : std::string();
}

int number(const std::string& s) {
  if (s.empty() || s.find_first_not_of("0123456789") != std::string::npos || s.size() > 9) return -1;
  return std::stoi(s);
}

std::pair<int, int> garrison_read(int province) {
  if (!bound()) return {-1, -1};
  text::Locked lock;
  const void* pr = province_ptr(province);
  if (!pr) return {-1, -1};
  const int most = number(evaluate("PROVINCE", pr, "[PROVINCE.GetHolding.GetMaxGarrisonSize|0]", false));
  const int now = number(evaluate("PROVINCE", pr, "[PROVINCE.GetHolding.GetCurrentGarrisonSize|0]", false));
  if (most <= 0 || now < 0) return {-1, -1};
  return {now, most};
}
}  // namespace

std::string county_culture(int province) {
  return record::kept("map.county_culture", nullptr, std::to_string(province),
                      county_expression(province, "[PROVINCE.GetCounty.GetCulture.GetNameNoTooltip]"));
}

std::string county_rite(int province) {
  return record::kept("map.county_rite", nullptr, std::to_string(province),
                      county_expression(province, "[PROVINCE.GetCounty.GetRite.GetNameNoTooltip]"));
}

std::string terrain(int province) {
  return record::kept("map.terrain", nullptr, std::to_string(province),
                      county_expression(province, "[PROVINCE.GetTerrain.GetNameNoTooltip]"));
}

std::pair<int, int> garrison(int province) {
  return record::kept("map.garrison", nullptr, std::to_string(province), garrison_read(province));
}

std::string name(const Place& p) { return record::kept("map.name", nullptr, p.key(), name_read(p)); }

std::string tooltip(const Place& p) { return record::kept("map.tooltip", nullptr, p.key(), tooltip_read(p)); }

void show(const Place& p, Source& source) {
  if (!bound()) return;
  const binding::Table& t = binding::table();
  if (!t.toasts.ingame_handler || !binding::known(t.at.handler_camera) || !binding::known(t.at.camera_step)) return;
  void* handler = binding::ingame_handler();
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

std::vector<uint32_t> selected_units() {
  std::vector<uint32_t> out;
  if (orders_bound())
    if (void* h = plain_map_handler()) out = selected_read(h);
  return record::kept("map.selected_units", nullptr, "", out);
}

static int unit_province_read(uint32_t unit) {
  if (!orders_bound()) return 0;
  text::Locked lock;
  const void* u = unit_ptr(unit);
  return u ? province_id_of(at<const void*>(u, binding::table().at.unit_location)) : 0;
}

static cm::Speeds unit_speeds_read(uint32_t unit) {
  cm::Speeds s = speeds();
  if (!orders_bound()) return s;
  const binding::Table& t = binding::table();
  text::Locked lock;
  const void* u = unit_ptr(unit);
  if (!u) return s;
  const double one = static_cast<double>(t.at.fixed_one);
  const double land = static_cast<double>(t.orders.land_speed(u)) / one;
  const double water = static_cast<double>(t.orders.water_speed(u)) / one;
  if (land > 0) s.army = land;
  if (water > 0) s.fleet = water;
  return s;
}

cm::Speeds unit_speeds(uint32_t unit) { return record::kept("map.unit_speeds", nullptr, std::to_string(unit), unit_speeds_read(unit)); }

int unit_province(uint32_t unit) { return record::kept("map.unit_province", nullptr, std::to_string(unit), unit_province_read(unit)); }

static std::string movement_read(int province) {
  if (!orders_bound()) return {};
  const binding::Table& t = binding::table();
  void* h = plain_map_handler();
  if (!h) return {};
  text::Locked lock;
  const void* p = province_ptr(province);
  if (!p) return {};
  void* info = static_cast<unsigned char*>(h) + t.at.handler_movement;
  t.orders.calc_movement(info, p);
  std::string text = t.orders.movement_tooltip(info).text;
  // it begins with the province's own tooltip (as its hover asks it: true, false, true), which the row before says
  const std::string own = t.map.province_tooltip(p, true, false, true).text;
  if (!own.empty() && text.compare(0, own.size(), own) == 0) text = text.substr(own.size());
  // put it back for the province under the mouse, as the game left it
  if (const void* hovered = province_ptr(at<int>(h, t.at.handler_hovered))) t.orders.calc_movement(info, hovered);
  return text;
}

namespace {
// The title pick's window while its GUI mode runs, with its confirmation window there; null otherwise.
void* pick_window(TitlePick* which) {
  const binding::Table& t = binding::table();
  const binding::Layout& a = t.at;
  if (!bound() || !t.picks_missing.empty() || !t.toasts.ingame_handler || !binding::known(a.handler_gui_mode) ||
      !binding::known(a.ingame_views) || !binding::known(a.pick_confirmation) || a.grant_titles_view < 0 ||
      a.revoke_title_view < 0)
    return nullptr;
  void* h = binding::ingame_handler();
  if (!h) return nullptr;
  const int mode = at<int>(h, a.handler_gui_mode);
  int view = -1;
  if (mode == a.grant_titles_mode) {
    view = a.grant_titles_view;
    if (which) *which = TitlePick::Grant;
  } else if (mode == a.revoke_title_mode) {
    view = a.revoke_title_view;
    if (which) *which = TitlePick::Revoke;
  } else {
    return nullptr;
  }
  void* window = at<void*>(h, a.ingame_views + static_cast<size_t>(view) * sizeof(void*));
  return window && at<void*>(window, a.pick_confirmation) ? window : nullptr;
}

TitlePick title_pick_read() {
  TitlePick which = TitlePick::None;
  return pick_window(&which) ? which : TitlePick::None;
}

std::string title_pick_tooltip_read(int province) {
  TitlePick which = TitlePick::None;
  void* window = pick_window(&which);
  if (!window) return {};
  const binding::TitlePicks& k = binding::table().picks;
  text::Locked lock;
  const void* p = province_ptr(province);
  if (!p) return {};
  return which == TitlePick::Grant ? k.grant_tooltip(window, p) : k.revoke_tooltip(window, p);
}
}  // namespace

std::string movement_readout(int province) {
  return record::kept("map.movement_readout", nullptr, std::to_string(province), movement_read(province));
}

int order_move(int province, bool append, bool gather) {
  if (!orders_bound()) return 0;
  const binding::Table& t = binding::table();
  const binding::Orders& o = t.orders;
  void* h = plain_map_handler();
  if (!h) return 0;
  text::Locked lock;
  const void* p = province_ptr(province);
  if (!p) return 0;
  void* audio = o.game_audio(t.rules.interface());
  int given = 0;
  for (uint32_t id : selected_read(h)) {
    const void* unit = unit_ptr(id);
    if (!unit || o.companion_ai(unit)) continue;
    const int type = o.order_type(unit, p, append ? 0 : 1);   // EArmyOption: 0 adds to the path (the game's Shift)
    if (type == 2 || !o.can_move(unit, type)) continue;      // 2: no order
    const void* const holder = unit;
    const void* const* capture = &holder;
    const int sound = o.sound_of(&capture);
    if (audio) o.play(audio, sound);
    alignas(16) unsigned char command[binding::kMoveCommandRoom] = {};
    // valid for 1, pathfinding 2, gathering 1 unless Ctrl, as OnRightMouseUp builds it
    o.command(command, 1, id, province, type, 2, gather ? 1 : 0);
    o.post(command, 0xe, nullptr);
    o.destroy(command);
    ++given;
  }
  return given;
}

namespace {
std::vector<uint32_t> title_pick_titles_read() {
  const binding::Layout& a = binding::table().at;
  void* window = pick_window(nullptr);
  if (!window || !binding::known(a.pick_items) || !binding::known(a.pick_item_count) || !a.pick_item_size ||
      !binding::known(a.pick_item_title))
    return {};
  const void* confirmation = at<const void*>(window, a.pick_confirmation);
  const unsigned char* items = at<const unsigned char*>(confirmation, a.pick_items);
  const int count = at<int>(confirmation, a.pick_item_count);
  std::vector<uint32_t> out;
  if (!items || count <= 0 || count > 10000) return out;
  for (int i = 0; i < count; ++i) out.push_back(at<uint32_t>(items + static_cast<size_t>(i) * a.pick_item_size, a.pick_item_title));
  return out;
}
}  // namespace

std::vector<uint32_t> title_pick_titles() {
  return record::kept("map.title_pick_titles", nullptr, "", title_pick_titles_read());
}

TitlePick title_pick() {
  return static_cast<TitlePick>(record::kept("map.title_pick", nullptr, "", static_cast<int>(title_pick_read())));
}

std::string title_pick_tooltip(int province) {
  return record::kept("map.title_pick_tooltip", nullptr, std::to_string(province), title_pick_tooltip_read(province));
}

void title_pick_select(uint32_t title) {
  TitlePick which = TitlePick::None;
  void* window = pick_window(&which);
  if (!window) return;
  const binding::TitlePicks& k = binding::table().picks;
  text::Locked lock;
  const void* t = title_ptr(title);
  if (!t) return;
  (which == TitlePick::Grant ? k.grant_select : k.revoke_select)(window, t);
}

namespace {
// The activity planner while its page picks a place (Destination Selection); null otherwise.
void* planner_picking() {
  const binding::Table& t = binding::table();
  const binding::Layout& a = t.at;
  if (!bound() || !t.activity_missing.empty() || !t.activity.tooltip || !t.activity.can_select || !t.activity.select ||
      !t.toasts.ingame_handler || !binding::known(a.handler_gui_mode) || !binding::known(a.ingame_views) ||
      a.activity_planner_view < 0 || a.activity_planner_mode < 0 || !binding::known(a.planner_editing) ||
      !binding::known(a.planner_stage) || a.planner_place_stage < 0)
    return nullptr;
  void* h = binding::ingame_handler();
  if (!h || at<int>(h, a.handler_gui_mode) != a.activity_planner_mode) return nullptr;
  void* planner = at<void*>(h, a.ingame_views + static_cast<size_t>(a.activity_planner_view) * sizeof(void*));
  return planner && at<int>(planner, a.planner_stage) == a.planner_place_stage && at<void*>(planner, a.planner_editing)
             ? planner
             : nullptr;
}

std::string activity_pick_tooltip_read(int province) {
  void* planner = planner_picking();
  if (!planner) return {};
  text::Locked lock;
  const void* p = province_ptr(province);
  return p ? binding::table().activity.tooltip(planner, p) : std::string();
}

std::vector<uint32_t> activity_pick_offered_read() {
  const binding::Layout& a = binding::table().at;
  void* planner = planner_picking();
  std::vector<uint32_t> out;
  if (!planner || !binding::known(a.planner_offered) || !binding::known(a.planner_offered_count)) return out;
  const int* ids = at<const int*>(planner, a.planner_offered);
  const int count = at<int>(planner, a.planner_offered_count);
  if (!ids || count <= 0 || count > 1000) return out;
  for (int i = 0; i < count; ++i) out.push_back(static_cast<uint32_t>(ids[i]));
  return out;
}
}  // namespace

bool activity_pick() { return record::kept("map.activity_pick", nullptr, "", planner_picking() != nullptr); }

std::string activity_pick_tooltip(int province) {
  return record::kept("map.activity_pick_tooltip", nullptr, std::to_string(province), activity_pick_tooltip_read(province));
}

std::vector<uint32_t> activity_pick_offered() {
  return record::kept("map.activity_pick_offered", nullptr, "", activity_pick_offered_read());
}

bool activity_pick_select(int province) {
  void* planner = planner_picking();
  if (!planner) return false;
  const binding::ActivityPicks& k = binding::table().activity;
  text::Locked lock;
  const void* p = province_ptr(province);
  if (!p || !k.can_select(planner, p, nullptr)) return false;
  k.select(planner, p);
  return true;
}

}  // namespace ck3::game::map
