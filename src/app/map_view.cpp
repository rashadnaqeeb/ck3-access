#include "app/map_view.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <map>
#include <optional>

#include "app/app.h"
#include "app/item_nodes.h"
#include "app/mod_settings.h"
#include "app/speech.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/loc.h"
#include "core/message_builder.h"
#include "core/overlay_screens.h"
#include "game/gui.h"
#include "game/keys.h"
#include "game/map.h"
#include "game/record.h"
#include "game/text.h"

namespace ck3::app {
namespace {

namespace cm = core::map;
namespace mf = core::map_fields;
using cm::Place;

// How long the lists and a tooltip are kept while you stay on a place: a cache's lifetime, not a wait.
constexpr double kKeep = 2.0;

double now_seconds() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

const char* direction_key(cm::Compass c) {
  switch (c) {
    case cm::Compass::North: return "map.north";
    case cm::Compass::NorthEast: return "map.north_east";
    case cm::Compass::East: return "map.east";
    case cm::Compass::SouthEast: return "map.south_east";
    case cm::Compass::South: return "map.south";
    case cm::Compass::SouthWest: return "map.south_west";
    case cm::Compass::West: return "map.west";
    case cm::Compass::NorthWest: return "map.north_west";
  }
  return "map.north";
}

const char* crossing_key(cm::Crossing c) {
  switch (c) {
    case cm::Crossing::Strait: return "map.strait";
    case cm::Crossing::River: return "map.river";
    case cm::Crossing::LargeRiver: return "map.large_river";
    default: return nullptr;
  }
}

std::string days_text(double days) {
  const int n = std::max(1, static_cast<int>(std::ceil(days - 1e-6)));   // a day begun is a day, as the game counts arrival
  return loc::text("map.days", {{"count", std::to_string(n)}});
}

// Whether a tooltip's line says who holds the place: a title's "Holder: Earl X" (opening with the game's concept
// of a holder) or a barony's "County Holder: You" (the game's MAP_COUNTY_HOLDER_MAIN_TEXT, in the game's language).
bool holder_line(const core::TextLine& line) {
  if (!line.links.empty() && line.links.front().kind == "GAME_CONCEPT" && line.links.front().key == "holder" &&
      line.text.compare(0, line.links.front().label.size(), line.links.front().label) == 0)
    return true;
  std::string county = game::localize("MAP_COUNTY_HOLDER_MAIN_TEXT");   // "County Holder: [CHARACTER...]"
  county = core::plain_game_text(county.substr(0, county.find('[')));
  while (!county.empty() && county.back() == ' ') county.pop_back();
  return !county.empty() && line.text.compare(0, county.size(), county) == 0;
}

// The game's tooltip as spoken runs, without the line that only repeats the place's name and the mouse's hints:
// `lead` who holds the place, said first (a listener hears in order: the user, 2026-11-22), `rest` the other lines
// in the game's order, with its heading (`#T`) moved to the end when `heading_last`.
struct Runs {
  std::string lead, rest;
};

void join(std::string& out, const std::string& text) {
  if (text.empty()) return;
  if (!out.empty()) {
    const loc::Punctuation& p = loc::current().punctuation();
    const char last = out.back();
    out += last == '.' || last == '!' || last == '?' || last == ':' ? p.words : p.sentence;
  }
  out += text;
}

Runs runs(const std::string& raw, const std::string& name, bool heading_last = false) {
  const core::GameText tip = core::clean_game_text(raw);
  // the click hints (`#I Click to view` and, on the next line, GO_TO_RIGHT_CLICK): the mouse's, not this view's
  const std::string go_to = core::plain_game_text(game::localize("GO_TO_RIGHT_CLICK"));
  Runs out;
  std::string headings;
  for (const core::TextLine& line : tip.lines) {
    if (line.text == name || (!go_to.empty() && line.text == go_to)) continue;
    if (!line.tags.empty() && std::all_of(line.tags.begin(), line.tags.end(), [](const std::string& t) { return t == "I"; }))
      continue;
    if (holder_line(line))
      join(out.lead, line.text);
    else if (heading_last && line.heading_level == 1)
      join(headings, line.text);
    else
      join(out.rest, line.text);
  }
  join(out.rest, headings);
  return out;
}

// The pick's or the march's readout as one run: what the pick or the order would do first, its realm heading last.
std::string summary(const std::string& raw) {
  Runs r = runs(raw, {}, true);
  join(r.lead, r.rest);
  return r.lead;
}

// Free browsing's place: one for the whole core, kept until the game is left.
std::optional<Place> g_free_place;

// The world regions of the geography tree: every `world_` region but the thematic ones that overlap the tree (the
// research's offline nesting: with these left out, 8 top regions cover every landed county, each split exactly by
// the regions under it).
bool in_geography(const std::string& key) {
  static const char* const kThemes[] = {"innovation", "horse_buildings", "earthquake"};
  for (const char* t : kThemes)
    if (key.find(t) != std::string::npos) return false;
  static const char* const kOverlapping[] = {"world_persian_empire", "world_persia", "world_atlantic", "world_himalaya",
                                             "world_asia_khitan_steppe", "world_asia_shiwei_steppe"};
  for (const char* o : kOverlapping)
    if (key == o) return false;
  return true;
}

// The regions the game leaves unnamed (it answers their key), and the mod's own names for them (the user,
// 2026-11-21).
const char* own_name_key(const std::string& key) {
  if (key == "world_africa_north_west") return "region.africa_north_west";
  if (key == "world_africa_north_east") return "region.africa_north_east";
  if (key == "world_africa_sahara_west") return "region.sahara_west";
  if (key == "world_africa_sahara_central") return "region.sahara_central";
  if (key == "world_asia_and_india") return "region.asia_and_india";
  if (key == "world_asia_north_east_and_korea") return "region.asia_north_east_and_korea";   // found live: a sixth
  return nullptr;
}

}  // namespace

std::string MapView::name(const Place& p) {
  const std::string n = game::map::name(p);
  if (!p.is_region()) return n;
  game::map::Source plain;
  const std::string key = plain.region_key(p.id);
  if (n == key)
    if (const char* own = own_name_key(key)) return loc::text(own);
  return n;
}

MapView::MapView(core::Screen& screen, bool free, std::string context)
    : screen_(screen), here_(free ? g_free_place : own_), free_(free), context_(std::move(context)) {}

namespace {
bool focus_in(const core::Key& stop) {
  const std::optional<core::Key> at = focused_stop();
  return at && *at == stop;
}
}  // namespace

std::vector<core::ScreenAction> MapView::actions(core::Key stop) {
  using map_view::kCapital;
  using map_view::kDown;
  using map_view::kDownGeography;
  using map_view::kNoGathering;
  using map_view::kUp;
  using map_view::kUpGeography;
  using map_view::kWaypoint;
  return {{std::string(kUp), [this, stop] { if (focus_in(stop)) up(); }},
          {std::string(kDown), [this, stop] { if (focus_in(stop)) down(); }},
          {std::string(kUpGeography), [this, stop] { if (focus_in(stop)) up(true); }},
          {std::string(kDownGeography), [this, stop] { if (focus_in(stop)) down(); }},
          {std::string(kWaypoint), [this, stop] { if (focus_in(stop) && on_march()) order(true, true); }},
          {std::string(kNoGathering), [this, stop] { if (focus_in(stop) && on_march()) order(false, false); }},
          {std::string(kCapital), [this, stop] { if (focus_in(stop)) to_capital(); }},
          // F12 in the map: this map's own layout; elsewhere in the window, the settings list
          {std::string(mod_settings::kOpen), [this, stop] {
             if (focus_in(stop)) mod_settings::open_map(context_);
             else mod_settings::open();
           }}};
}

void MapView::update(const core::Key& stop) {
  const bool now = focus_in(stop);
  if (now && !was_in_) entered();
  was_in_ = now;
}

game::map::Source MapView::source() {
  // the regions are the map's definitions: worked out once per game, and again for a recording (game/record.h)
  if (regions_generation_ != game::record::generation()) {
    game::text::Locked lock;
    game::map::Source plain;
    seas_.build(plain, "sea_");
    world_.build(plain, "world_", in_geography);
    regions_generation_ = game::record::generation();
  }
  game::map::Source s;
  s.seas = &seas_;
  s.world = &world_;
  return s;
}

uint32_t MapView::capital() {
  if (capital_generation_ != game::record::generation()) {
    capital_ = game::map::capital_barony();
    capital_generation_ = game::record::generation();
  }
  return capital_;
}

std::optional<Place> MapView::here() {
  if (!game::map::available()) return std::nullopt;
  game::text::Locked lock;
  game::map::Source source = this->source();
  const uint32_t capital = this->capital();
  if (here_ && cm::exists(source, *here_)) return here_;
  if (capital == cm::kNoTitle) return std::nullopt;
  here_ = Place::title(capital);
  return here_;
}

const MapView::Lists& MapView::lists(const Place& p) {
  const double now = now_seconds();
  if (lists_.place == p && lists_.at >= 0 && now - lists_.at < kKeep && lists_.generation == game::record::generation())
    return lists_;
  game::text::Locked lock;
  game::map::Source source = this->source();
  lists_.place = p;
  lists_.children = cm::children(source, p);
  // the days at the real speed of what is moved: the selected army's own, else an army at 100%
  lists_.neighbours = cm::neighbours(source, p, units_.empty() ? game::map::speeds() : game::map::unit_speeds(units_.front()));
  lists_.at = now;
  lists_.generation = game::record::generation();
  return lists_;
}

std::string MapView::tooltip(const Place& p) {
  const double now = now_seconds();
  auto it = tips_.find(p);
  if (it != tips_.end() && now - it->second.at < kKeep && it->second.generation == game::record::generation())
    return it->second.text;
  const std::string text = game::map::tooltip(p);
  tips_[p] = {text, now, game::record::generation()};
  return text;
}

core::ControlId MapView::march_id() const { return core::ControlId::structural(core::Key(prefix_ + "march")); }

int MapView::province_of(const Place& p) {
  if (p.is_province()) return static_cast<int>(p.id);
  if (!p.is_title()) return 0;
  game::map::Source source = this->source();
  const core::map::TitleFacts f = source.title(p.id);
  return f.tier == 1 ? f.province : 0;
}

std::string MapView::readout(int province) {
  const double now = now_seconds();
  if (readout_.province == province && now - readout_.at < kKeep && readout_.generation == game::record::generation())
    return readout_.text;
  readout_ = {province,
              picking_   ? game::map::title_pick_tooltip(province)
              : placing_ ? game::map::activity_pick_tooltip(province)
                         : game::map::movement_readout(province),
              now,
              game::record::generation()};
  return readout_.text;
}

MapView::Sorted MapView::sorted(const Place& p) {
  const std::string raw = tooltip(p);
  const std::string own = name(p);
  const int province = province_of(p);
  const std::string terrain = province > 0 ? game::map::terrain(province) : std::string();
  // the game's own words before each line's value ("Prosperity: ", "Winter Severity: "), in the game's language
  auto head = [](const char* key) {
    std::string t = game::localize(key);
    t = core::plain_game_text(t.substr(0, t.find('[')));
    while (!t.empty() && t.back() == ' ') t.pop_back();
    return t;
  };
  const std::string prosperity = head("PROVINCE_TOOLTIP_PROSPERITY"), winter = head("PROVINCE_TOOLTIP_WINTER");
  auto starts = [](const std::string& line, const std::string& h) { return !h.empty() && line.compare(0, h.size(), h) == 0; };
  const core::GameText tip = core::clean_game_text(raw);
  const std::string go_to = core::plain_game_text(game::localize("GO_TO_RIGHT_CLICK"));
  Sorted out;
  for (const core::TextLine& line : tip.lines) {
    if (line.text == own || (!go_to.empty() && line.text == go_to)) continue;
    if (!line.tags.empty() && std::all_of(line.tags.begin(), line.tags.end(), [](const std::string& t) { return t == "I"; }))
      continue;   // the mouse's click hints
    std::optional<mf::Field> f;
    if (holder_line(line)) f = mf::Field::Holder;
    else if (starts(line.text, prosperity)) f = mf::Field::Prosperity;
    else if (starts(line.text, winter)) f = mf::Field::Winter;
    else if (!terrain.empty() && line.text == terrain) f = mf::Field::Terrain;
    join(f ? out.lines[*f] : out.rest, line.text);
  }
  return out;
}

std::string MapView::row_text(const Place& p, const cm::Neighbour* n) {
  core::MessageBuilder m;
  m.list_item().fragment(name(p));
  const Sorted s = sorted(p);
  const int county = county_province(p);
  for (const mf::Entry& e : mod_settings::map_layout(context_)) {
    if (!e.on) continue;
    std::string said;
    switch (e.field) {
      case mf::Field::Direction:
        if (n) said = loc::text(direction_key(n->direction));
        break;
      case mf::Field::Days:
        if (n) said = n->impassable ? loc::text("map.impassable") : days_text(n->days);
        break;
      case mf::Field::Crossing:
        if (n && !n->impassable)
          if (const char* k = crossing_key(n->crossing)) said = loc::text(k);
        break;
      case mf::Field::Culture:
        if (county > 0) said = game::map::county_culture(county);
        break;
      case mf::Field::Faith:
        if (county > 0) said = game::map::county_rite(county);
        break;
      case mf::Field::Garrison:
        if (county > 0 && province_of(p) == county) {   // a barony's holding
          const auto [now, most] = game::map::garrison(county);
          if (most > 0) said = loc::text("map.garrison", {{"current", std::to_string(now)}, {"max", std::to_string(most)}});
        }
        break;
      default:
        if (const auto it = s.lines.find(e.field); it != s.lines.end()) said = it->second;
    }
    m.list_item().fragment(said);
  }
  return m.build();
}

int MapView::county_province(const Place& p) {
  if (!p.is_title()) return 0;
  game::map::Source source = this->source();
  const core::map::TitleFacts f = source.title(p.id);
  if (f.tier == 1) return f.province;
  if (f.tier != 2 || f.children.empty()) return 0;
  return source.title(f.children.front()).province;   // a county's capital barony
}

int MapView::pick_province(const Place& p) {
  if (!p.is_title()) return 0;
  game::map::Source source = this->source();
  core::map::TitleFacts f = source.title(p.id);
  // above the county, a title of the window's list: its capital county's
  if (f.tier > 2) {
    const auto& titles = picks_.titles;
    if (std::find(titles.begin(), titles.end(), p.id) == titles.end() || f.capital == core::map::kNoTitle) return 0;
    f = source.title(f.capital);
  }
  if (f.tier == 1) return f.province;
  if (f.tier != 2 || f.children.empty()) return 0;
  return source.title(f.children.front()).province;   // a county's capital barony
}

void MapView::pick_title() {
  const std::optional<Place> at = here();
  if (!at || !picking_) return;
  const int province = pick_province(*at);
  if (province <= 0) return;
  game::map::title_pick_select(at->id);
  readout_ = {};
  const std::string said = summary(readout(province));
  speech::speak(said.empty() ? loc::text("map.not_pickable") : said, true);
}

void MapView::pick_place() {
  const std::optional<Place> at = here();
  if (!at || !placing_) return;
  const int province = province_of(*at);
  if (province <= 0) return;
  if (game::map::activity_pick_select(province)) {
    readout_ = {};
    speech::speak(name(*at), true);
    return;
  }
  const std::string said = summary(readout(province));
  speech::speak(said.empty() ? loc::text("map.not_pickable") : said, true);
}

void MapView::follow_selection() {
  const std::vector<uint32_t> units = game::map::selected_units();
  if (units == units_) return;
  units_ = units;
  readout_ = {};
  lists_.at = -1;   // the days are at the army's speed
  if (units_.empty()) return;
  // a new selection: the view goes to where the army stands
  const int province = game::map::unit_province(units_.front());
  if (province <= 0) return;
  const Place at = game::map::place_of_province(province);
  if (here_ && *here_ == at) return;
  here_ = at;
  lists_.at = -1;
}

void MapView::order(bool append, bool gather) {
  const std::optional<Place> at = here();
  if (!at || units_.empty()) return;
  const int province = province_of(*at);
  if (province <= 0) return;
  const int given = game::map::order_move(province, append, gather);
  readout_ = {};
  speech::speak(given > 0 ? loc::text(append ? "map.waypoint_added" : "map.ordered") : loc::text("map.no_order"), true);
}

bool MapView::on_march() const {
  const std::optional<core::ControlId> row = focused_row();
  return row && *row == march_id();
}

core::ControlId MapView::here_id(const Place& p) const {
  return core::ControlId::structural(core::Key(prefix_ + "here/" + p.key()));
}

void MapView::build(core::GraphBuilder& b, const std::string& prefix, game::Widget near) {
  prefix_ = prefix;
  follow_selection();
  const std::optional<Place> at = here();
  if (!at) {
    b.add_label(core::ControlId::structural(core::Key(prefix + "unavailable")),
                [] { return loc::text("map.unavailable"); });
    return;
  }
  const Place here = *at;
  const Lists& l = lists(here);
  // a pick's window asks the game which pick runs; free browsing makes none
  const bool picking = !free_ && game::map::title_pick() != game::map::TitlePick::None;
  if (picking != picking_) readout_ = {};
  picking_ = picking;
  picks_.titles = picking_ ? game::map::title_pick_titles() : std::vector<uint32_t>{};
  const bool placing = !free_ && game::map::activity_pick();
  if (placing != placing_) readout_ = {};
  placing_ = placing;
  offered_ = placing_ ? game::map::activity_pick_offered() : std::vector<uint32_t>{};

  // A place's row: its name, then the items of this map's layout (mod_settings.h) that the place has, then, after
  // its position, the rest of the game's tooltip; Space opens the tooltip.
  auto row = [this, near](const Place& p, std::optional<cm::Neighbour> n, std::function<void()> activate) {
    auto label = [this, p, n] { return row_text(p, n ? &*n : nullptr); };
    core::NodeVtablePtr vt = core::controls::text(label, [this, p, near] {
      const std::string tip = tooltip(p);
      if (tip.empty()) return;   // a region has none
      std::shared_ptr<core::TooltipDoc> doc = ItemNodes::text_doc(tip, near);
      if (doc) lend_holder(p, tip, *doc, near);
      core::TooltipScreen::follow(screen_, std::move(doc), {});
    });
    vt->announcements.push_back(core::controls::tooltip_part([this, p] { return sorted(p).rest; }));
    vt->search_text = [this, p] { return name(p); };
    if (activate) vt->on_activate = std::move(activate);
    return vt;
  };

  b.set_region(core::Key(prefix + "region/here"));
  // Enter on the place opens its title's view, as a click on the title's name does; a sea or a region has none
  b.add_item(here_id(here), row(here, std::nullopt, here.is_title() ? std::function<void()>([id = here.id] {
    game::open_tag("TITLE," + std::to_string(id));
  }) : std::function<void()>()));

  // The selected armies' march, where they can be ordered: a barony, or a province with no barony.
  if (!units_.empty() && !here.is_region() && province_of(here) > 0) {
    b.set_region(core::Key(prefix + "region/action"));
    const int province = province_of(here);
    auto label = [this, province] {
      core::MessageBuilder m;
      m.list_item().fragment(loc::text("map.march_here"));
      m.list_item().fragment(summary(readout(province)));
      return m.build();
    };
    b.add_item(march_id(), core::controls::button(label, [this] { order(false, true); }));
  }

  // The title pick's row, at a county and its baronies: the pick window's own word for the place (whether it can be
  // picked, is picked, or why not); Enter picks or unpicks it.
  if (picking_ && pick_province(here) > 0) {
    b.set_region(core::Key(prefix + "region/action"));
    const int province = pick_province(here);
    auto label = [this, province] {
      const std::string said = summary(readout(province));
      return said.empty() ? loc::text("map.not_pickable") : said;
    };
    b.add_item(core::ControlId::structural(core::Key(prefix + "pick")), core::controls::button(label, [this] { pick_title(); }));
  }

  // The activity planner's row, at a barony: the planner's own word for the place (what it offers, or why not);
  // Enter picks it.
  if (placing_ && province_of(here) > 0 && here.is_title()) {
    b.set_region(core::Key(prefix + "region/action"));
    const int province = province_of(here);
    auto label = [this, province] {
      const std::string said = summary(readout(province));
      return said.empty() ? loc::text("map.not_pickable") : said;
    };
    b.add_item(core::ControlId::structural(core::Key(prefix + "place")), core::controls::button(label, [this] { pick_place(); }));
  }

  if (!l.children.empty()) {
    b.set_region(core::Key(prefix + "region/under"));
    b.push_context(loc::text("map.under"));
    for (const Place& c : l.children)
      b.add_item(core::ControlId::structural(core::Key(prefix + "under/" + c.key())),
                 row(c, std::nullopt, [this, here, c] {
                   came_down_from_[c] = here;
                   go(c);
                 }));
    b.pop_context();
  }
  if (!l.neighbours.empty()) {
    b.set_region(core::Key(prefix + "region/neighbours"));
    b.push_context(loc::text("map.neighbours"));
    for (const cm::Neighbour& n : l.neighbours)
      b.add_item(core::ControlId::structural(core::Key(prefix + "neighbour/" + n.place.key())),
                 row(n.place, n, [this, n] { go(n.place); }));
    b.pop_context();
  }
  // The pick window's own list: the titles it offers, in its order; Enter goes there.
  if (!picks_.titles.empty()) {
    b.set_region(core::Key(prefix + "region/targets"));
    b.push_context(loc::text("map.targets"));
    for (uint32_t id : picks_.titles) {
      const Place t = Place::title(id);
      b.add_item(core::ControlId::structural(core::Key(prefix + "target/" + t.key())), row(t, std::nullopt, [this, t] { go(t); }));
    }
    b.pop_context();
  }
  // The planner's pins: the places it offers first, in its order; Enter goes there.
  if (!offered_.empty()) {
    b.set_region(core::Key(prefix + "region/targets"));
    b.push_context(loc::text("map.targets"));
    for (uint32_t id : offered_) {
      const Place t = game::map::place_of_province(static_cast<int>(id));
      b.add_item(core::ControlId::structural(core::Key(prefix + "target/" + t.key())), row(t, std::nullopt, [this, t] { go(t); }));
    }
    b.pop_context();
  }
  b.set_region({});
}

void MapView::go(const Place& p) {
  here_ = p;
  lists_.at = -1;
  game::map::Source source = this->source();
  game::map::show(p, source);
  focus_row(here_id(p));
}

void MapView::up(bool geography) {
  const std::optional<Place> at = here();
  if (!at) return;
  std::optional<Place> liege;
  {
    game::text::Locked lock;
    game::map::Source source = this->source();
    if (geography) {
      const auto came = came_down_from_.find(*at);
      liege = cm::up_geography(source, *at, came == came_down_from_.end() ? std::nullopt : std::optional<Place>(came->second));
    } else {
      liege = cm::up(source, *at);
    }
  }
  if (!liege) {
    speech::speak(loc::text("map.top"), true);
    return;
  }
  came_up_from_[*liege] = *at;
  go(*liege);
}

void MapView::down() {
  const std::optional<Place> at = here();
  if (!at) return;
  std::optional<Place> child;
  {
    game::text::Locked lock;
    game::map::Source source = this->source();
    const auto remembered = came_up_from_.find(*at);
    child = cm::down(source, *at, remembered == came_up_from_.end() ? std::nullopt : std::optional<Place>(remembered->second),
                     capital());
  }
  if (!child) {
    speech::speak(loc::text("map.bottom"), true);
    return;
  }
  came_down_from_[*child] = *at;
  go(*child);
}

void MapView::lend_holder(const Place& p, const std::string& tip, core::TooltipDoc& doc, game::Widget near) {
  if (!p.is_title()) return;
  game::map::Source source = this->source();
  const core::map::TitleFacts f = source.title(p.id);
  if (f.tier != 1 || f.liege == core::map::kNoTitle) return;
  // A barony's hover names its county's holder without a link ("County Holder: You"); the county's own tooltip
  // carries him as one ("Holder: Petty King Murchad", ONCLICK and TOOLTIP): its row lends the barony's the link
  // Space follows and the click Enter makes. Both documents have a row per line of their text.
  auto holder_row = [](const core::GameText& text) -> std::optional<std::size_t> {
    for (std::size_t i = 0; i < text.lines.size(); ++i)
      if (holder_line(text.lines[i])) return i;
    return std::nullopt;
  };
  const std::optional<std::size_t> mine = holder_row(core::clean_game_text(tip));
  if (!mine || *mine >= doc.rows.size() || doc.rows[*mine].activate) return;
  const std::string county_tip = tooltip(Place::title(f.liege));
  const std::optional<std::size_t> theirs = holder_row(core::clean_game_text(county_tip));
  const std::shared_ptr<core::TooltipDoc> county = theirs ? ItemNodes::text_doc(county_tip, near) : nullptr;
  if (!county || *theirs >= county->rows.size()) return;
  doc.rows[*mine].links = county->rows[*theirs].links;
  doc.rows[*mine].activate = county->rows[*theirs].activate;
}

void MapView::to_capital() {
  const uint32_t capital = this->capital();
  if (capital == cm::kNoTitle) {
    speech::speak(loc::text("map.no_capital"), true);
    return;
  }
  go(Place::title(capital));
}

void MapView::entered() {
  if (const std::optional<Place> at = here()) {
    game::map::Source source = this->source();
    game::map::show(*at, source);
  }
}

void MapView::focus_here() {
  if (const std::optional<Place> at = here()) focus_row(here_id(*at));
}

void MapView::reset() {
  here_.reset();
  came_up_from_.clear();
  capital_generation_ = -1;
  regions_generation_ = -1;
  seas_ = {};
  world_ = {};
  came_down_from_.clear();
  lists_ = {};
  tips_.clear();
  units_.clear();
  readout_ = {};
}

namespace map_view {
std::string place() { return g_free_place ? g_free_place->key() : std::string(); }
void restore(const std::string& key) {
  if (const std::optional<Place> p = Place::parse(key)) g_free_place = p;
}
void register_keys(core::InputManager& m) {
  m.register_action(std::string(kUp), loc::Message::localized("ui", "action." + std::string(kUp)), core::InputCategory::Map, [] { act_on_current(kUp); }).bind(game::keys::PageUp);
  m.register_action(std::string(kDown), loc::Message::localized("ui", "action." + std::string(kDown)), core::InputCategory::Map, [] { act_on_current(kDown); })
      .bind(game::keys::PageDown);
  m.register_action(std::string(kUpGeography), loc::Message::localized("ui", "action." + std::string(kUpGeography)), core::InputCategory::Map, [] { act_on_current(kUpGeography); })
      .bind(game::keys::PageUp, false, true);
  m.register_action(std::string(kDownGeography), loc::Message::localized("ui", "action." + std::string(kDownGeography)), core::InputCategory::Map, [] { act_on_current(kDownGeography); })
      .bind(game::keys::PageDown, false, true);
  m.register_action(std::string(kWaypoint), loc::Message::localized("ui", "action." + std::string(kWaypoint)), core::InputCategory::Map, [] { act_on_current(kWaypoint); })
      .bind(game::keys::Return, false, true);
  m.register_action(std::string(kNoGathering), loc::Message::localized("ui", "action." + std::string(kNoGathering)), core::InputCategory::Map, [] { act_on_current(kNoGathering); })
      .bind(game::keys::Return, true, false);
  m.register_action(std::string(kCapital), loc::Message::localized("ui", "action." + std::string(kCapital)), core::InputCategory::Map, [] { act_on_current(kCapital); })
      .bind(game::keys::S, false, true);
}

std::string describe_regions() {
  game::map::Source plain;
  if (!game::map::available()) return "the map is not available\n";
  game::text::Locked lock;
  core::map::RegionTree world;
  world.build(plain, "world_", in_geography);
  std::string out;
  std::function<void(uint32_t, int)> walk = [&](uint32_t r, int depth) {
    out += std::string(static_cast<std::size_t>(depth) * 2, ' ') + plain.region_key(r) + " \"" +
           game::map::name(Place::region(r)) + "\" " + std::to_string(world.size(r)) + " provinces, " +
           std::to_string(world.direct_provinces(r).size()) + " in no region under it\n";
    for (uint32_t c : world.child_regions(r)) walk(c, depth + 1);
  };
  for (uint32_t r : world.roots()) walk(r, 0);
  // provinces in more than one region of the tree that is not the other's parent: the overlaps
  int overlaps = 0;
  std::map<std::string, int> pairs;
  for (int p = 1; p < 15000; ++p) {
    const std::vector<uint32_t> h = world.holding(p);
    for (std::size_t i = 1; i < h.size(); ++i)
      if (!world.contains(h[i], h[i - 1])) {
        ++overlaps;
        ++pairs[plain.region_key(h[i - 1]) + " / " + plain.region_key(h[i])];
        break;
      }
  }
  out += std::to_string(overlaps) + " provinces in two regions neither of which holds the other\n";
  for (const auto& [pair, n] : pairs) out += "  " + pair + ": " + std::to_string(n) + "\n";
  return out;
}
}  // namespace map_view

}  // namespace ck3::app
