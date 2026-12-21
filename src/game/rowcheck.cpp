// rowcheck.h: the binding checked in the running game. No offset and no symbol spelling lives here: every number is
// the binding's (game/binding.h).
#include "game/rowcheck.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "game/binding.h"
#include "game/build.h"
#include "game/gui.h"
#include "game/internal.h"
#include "game/map.h"
#include "game/scan.h"
#include "game/text.h"
#include "game/views.h"
#include "host.h"

namespace ck3::game {
namespace {

struct Report {
  std::string out;
  int pass = 0, fail = 0, skip = 0;
  void line(const char* verdict, const std::string& name, const std::string& what) {
    out += std::string(verdict) + " " + name + ": " + what + "\n";
  }
  void check(bool ok, const std::string& name, const std::string& what) {
    line(ok ? "PASS" : "FAIL", name, what);
    ++(ok ? pass : fail);
  }
  void skipped(const std::string& name, const std::string& why) {
    line("SKIP", name, why);
    ++skip;
  }
};

template <class T>
bool read(const void* base, size_t offset, T* out) {
  const Services* sv = internal::services();
  return sv && base && binding::known(offset) && sv->read(static_cast<const char*>(base) + offset, out, sizeof(T));
}

std::string cut(std::string s, size_t n = 60) {
  for (char& c : s)
    if (c == '\n' || c == '\r') c = ' ';
  return s.size() > n ? s.substr(0, n) + "..." : s;
}

// Every in-game view slot of the handler holds an object of the class the binding names for it (Setup makes them all,
// so in a game none is missing). A wrong number reads another view, whose class says so.
void check_views(Report& r) {
  const binding::Table& t = binding::table();
  const void* handler = binding::ingame_handler();
  if (!handler) return r.skipped("views", "not in a game");
  if (!binding::known(t.at.ingame_views) || !t.at.window_view_count) return r.check(false, "views", "no table");
  int good = 0;
  std::string wrong;
  for (size_t i = 0; i < t.at.window_view_count; ++i) {
    void* view = nullptr;
    const auto& v = t.at.window_views[i];
    const bool got = read(handler, t.at.ingame_views + static_cast<size_t>(v.view) * sizeof(void*), &view) && view;
    const std::string cls = got ? binding::class_name(view) : std::string("(none)");
    if (cls == v.cls) ++good;
    else wrong += std::string(wrong.empty() ? "" : ", ") + v.cls + " is " + cls;
  }
  r.check(wrong.empty(), "views", std::to_string(good) + " of " + std::to_string(t.at.window_view_count) +
                                      " of their class" + (wrong.empty() ? "" : "; " + cut(wrong, 400)));
}

// The windows and objects the game keeps inside others, each found through rows and checked by its class on the way.
void objects(Report& r) {
  const bool in_game = binding::ingame_handler() != nullptr;
  struct Id { const char* id; bool game_only, frontend_only; };
  const Id ids[] = {{"settings", false, false}, {"game_rules", false, false}, {"encyclopedia", false, false},
                    {"achievements", false, false}, {"account", false, false}, {"events", false, false},
                    {"dialogs", false, false}, {"potential_councillor", true, false}, {"lobby", true, false},
                    {"join_game", false, true}, {"CFrontEndMainView", false, true}};
  for (const Id& id : ids) {
    const std::string name = std::string("object ") + id.id;
    if (id.game_only && !in_game) { r.skipped(name, "not in a game"); continue; }
    if (id.frontend_only && in_game) { r.skipped(name, "in a game"); continue; }
    const std::optional<std::vector<Widget>> ws = views::windows(id.id);
    // Found means its way is known and every object on it of its class; empty (none open now) is fine for a list.
    r.check(ws.has_value(), name, !ws ? "cannot be known: a row or a class on its way is wrong"
                                      : std::to_string(ws->size()) + " window(s)" +
                                            (ws->empty() ? "" : ", " + class_name(ws->front())));
  }
}

void localization(Report& r) {
  const std::string dread = localize("game_concept_dread");
  r.check(!dread.empty() && dread != "game_concept_dread", "localize", "game_concept_dread = " + cut(dread));
  const std::string missing = localize("ck3access_no_such_key");
  r.check(missing.empty() || missing == "ck3access_no_such_key", "localize missing", "an unknown key gives '" + cut(missing) + "'");
}

void text_engine(Report& r) {
  if (!text::available()) return r.check(false, "text", "the text engine is not bound");
  if (!binding::ingame_handler()) return r.skipped("text", "not in a game");
  const std::string name = text::evaluate("[GetPlayer.GetFullNameNoTooltip]");
  r.check(!name.empty(), "text", "the player is " + cut(name));
}

// An expression in a widget's own data contexts: the player, whom the HUD's bottom bar has as its context, reached from
// a widget inside it by the bare "Character". (Every widget's contexts are looked over in the walk below.)
void contexts(Report& r) {
  const binding::Table& t = binding::table();
  const binding::Layout& at = t.at;
  if (!t.contexts.fetch || !t.contexts.set_current || !t.contexts.localize || !binding::known(at.widget_data))
    return r.skipped("contexts", "not bound");
  if (!binding::ingame_handler()) return r.skipped("contexts", "not in a game");
  const Widget bar = find(root(), "bottom_bar");
  if (!bar) return r.skipped("contexts", "no bottom bar on the screen");
  const std::vector<Widget> inside = shown_children(bar);
  const Widget from = inside.empty() ? bar : inside.front();
  const std::string player = text::evaluate("[GetPlayer.GetFullNameNoTooltip]");
  const std::string said = text::evaluate_in(from, "[Character.GetFullNameNoTooltip]");
  r.check(!said.empty() && said == player, "contexts", "Character in the bottom bar is '" + cut(said) + "'");
  const std::string global = text::evaluate_in(from, "[GetPlayer.GetFullNameNoTooltip]");
  r.check(!global.empty() && global == player, "contexts global", "GetPlayer in the bottom bar is '" + cut(global) + "'");
  const void* left = t.contexts.set_current(nullptr);
  t.contexts.set_current(left);
  r.check(left == nullptr, "contexts restored", left ? "the thread's current contexts are still set" : "none left set");
}

// The activity planner while it picks a place (open one and choose a kind to have it checked): the places it offers are
// provinces, each can be chosen, and each has its tooltip. Nothing is chosen.
void activity_planner(Report& r) {
  const binding::Table& t = binding::table();
  if (!t.activity.tooltip || !t.activity.can_select || !t.activity.select || !binding::known(t.at.planner_editing))
    return r.skipped("activity planner", "not bound");
  if (!map::activity_pick()) return r.skipped("activity planner", "no activity's place is being picked");
  const std::vector<uint32_t> offered = map::activity_pick_offered();
  map::Source src;
  int provinces = 0, told = 0;
  for (uint32_t id : offered) {
    {
      text::Locked lock;
      if (src.province(static_cast<int>(id)).exists) ++provinces;
    }
    if (!map::activity_pick_tooltip(static_cast<int>(id)).empty()) ++told;
  }
  const int n = static_cast<int>(offered.size());
  r.check(n > 0 && provinces == n && told == n, "activity planner",
          std::to_string(n) + " places offered, " + std::to_string(provinces) + " provinces, " + std::to_string(told) +
              " with a tooltip" + (n ? ": " + cut(map::activity_pick_tooltip(static_cast<int>(offered.front()))) : ""));
}

void map_tables(Report& r) {
  if (!binding::ingame_handler()) return r.skipped("map", "not in a game");
  if (!map::available()) return r.check(false, "map", "not available in a game");
  text::Locked lock;
  map::Source src;
  const uint32_t capital = map::capital_barony();
  const core::map::TitleFacts barony = src.title(capital);
  r.check(capital != core::map::kNoTitle && barony.exists && barony.tier == 1 && barony.province > 0, "map capital",
          "barony " + std::to_string(capital) + ", tier " + std::to_string(barony.tier) + ", province " +
              std::to_string(barony.province));
  const core::map::ProvinceFacts p = src.province(barony.province);
  r.check(p.exists && p.barony == capital && !p.adjacent.empty(), "map province",
          std::to_string(p.adjacent.size()) + " neighbours, its barony " + (p.barony == capital ? "the capital" : "another"));
  const core::map::TitleFacts county = src.title(barony.liege);
  r.check(county.exists && county.tier == 2, "map liege", "the barony's de jure liege is tier " + std::to_string(county.tier));
  const std::string place = map::name(map::Place::title(capital));
  r.check(!place.empty(), "map name", cut(place));
  const std::string terrain = map::terrain(barony.province);
  r.check(!terrain.empty(), "map terrain", cut(terrain));
  r.check(src.region_count() > 0 && !src.region_key(0).empty(), "map regions",
          std::to_string(src.region_count()) + ", the first " + cut(src.region_key(0)));
  const core::map::Speeds s = map::speeds();
  r.check(s.army > 0 && s.army < 1000 && s.fleet > 0 && s.fleet < 1000 && s.embark >= 0 && s.disembark >= 0, "map speeds",
          std::to_string(s.army) + " " + std::to_string(s.fleet) + " " + std::to_string(s.embark) + " " + std::to_string(s.disembark));
}

// The widget tree as it is now: what the drawing classes keep (the pressed-in flag, the frame), the grids, and where
// widgets are drawn. Plausible values only: a wrong offset reads garbage, which is rarely all small and in range.
void widgets(Report& r) {
  const binding::Layout& at = binding::table().at;
  int count = 0, unnamed_class = 0, frames = 0, bad_frames = 0, pressed = 0, grids = 0, bad_grids = 0;
  int in_view = 0, bad_in_view = 0, extents = 0, bad_extents = 0, placed = 0, unplaced = 0, off_screen = 0, texts = 0;
  // Every picture names the same one allocator: a picture's place that is wrong by even 8 bytes reads something else
  // there (the frame alone is small whatever is read).
  int sprites = 0, bad_sprites = 0, bad_pressed = 0;
  int with_data = 0, bad_data = 0, held = 0, overrides = 0;
  const char* allocator = nullptr;
  std::string allocator_name;
  std::function<void(Widget, int)> walk = [&](Widget w, int depth) {
    if (!w || depth > 60 || count > 50000) return;
    ++count;
    if (class_name(w).empty()) ++unnamed_class;
    if (is_text(w) && !raw_text(w).empty()) ++texts;
    if (const std::optional<int> f = frame(w)) { ++frames; if (*f < 0 || *f > 256) ++bad_frames; }
    const void* gfx = nullptr;
    if (binding::known(at.sprite_allocator) && read(w, at.widget_gfx, &gfx) && gfx) {
      if (const std::optional<size_t> sprite = binding::gfx_sprite(gfx)) {
        ++sprites;
        const void* object = nullptr;
        uintptr_t vptr = 0;
        const char* key = read(gfx, *sprite + at.sprite_allocator, &object) && read(object, 0, &vptr) && vptr
                              ? binding::class_key(object) : nullptr;
        if (key && !allocator) { allocator = key; allocator_name = binding::class_name(object); }
        if (!key || key != allocator) ++bad_sprites;
      }
    }
    if (pressed_in(w)) {
      ++pressed;
      // A bool: a wrong place reads other bytes, which are seldom all 0 or 1.
      const void* drawn = nullptr;
      unsigned char down = 0;
      const std::optional<size_t> at_down = read(w, at.widget_gfx, &drawn) && drawn ? binding::down_flag(drawn) : std::nullopt;
      if (at_down && read(drawn, *at_down, &down) && down > 1) ++bad_pressed;
    }
    const void* props = nullptr;
    if (binding::known(at.widget_data) && read(w, at.widget_data, &props) && props) {
      ++with_data;
      // Each context's type an index, its flag 0 or 1, its variant one of four or none; the override a widget or null.
      const void* list = nullptr;
      const void* over = nullptr;
      int n = -1;
      bool good = read(props, at.data_contexts, &list) && read(props, at.data_context_count, &n) &&
                  read(props, at.data_parent_override, &over) && n >= 0 && n <= 64 && (n == 0 || list);
      for (int i = 0; good && i < n; ++i) {
        const char* e = static_cast<const char*>(list) + static_cast<size_t>(i) * at.data_context_size;
        int8_t variant = -2;   // the low byte is the index on both machines
        int32_t type = -1;
        uint8_t enabled = 2;
        good = read(e, at.data_context_variant, &variant) && read(e, at.data_context_type, &type) &&
               read(e, at.data_context_enabled, &enabled) && variant >= -1 && variant <= 3 && type >= 0 &&
               type < 100000 && enabled <= 1;
        ++held;
      }
      uintptr_t vptr = 0;
      if (good && over) ++overrides;
      if (good && over) good = read(over, 0, &vptr) && vptr && binding::class_key(over);
      if (!good) ++bad_data;
    }
    if (is_grid(w)) {
      ++grids;
      const int cols = grid_columns(w);
      const size_t items = grid_items(w).size();
      if (cols < -1 || cols > 1000 || items > 100000) ++bad_grids;
      unsigned char only = 0;
      if (read(w, at.grid_in_view_only, &only)) { only > 1 ? ++bad_in_view : only ? ++in_view : 0; }
      // The whole list's extent holds every entry built, in no more columns than the grid puts side by side: a wrong
      // place reads a slot short of them, or nonsense.
      if (const std::optional<std::pair<int, int>> ext = grid_extent(w)) {
        ++extents;
        // nor more columns than the grid puts side by side
        // and a grid that builds every entry fills exactly the slots it built
        const std::vector<GridItem> built = grid_items(w);
        int max_col = -1, max_row = -1;
        for (const GridItem& gi : built) { max_col = std::max(max_col, gi.column); max_row = std::max(max_row, gi.row); }
        const bool whole = !only && !built.empty();
        if (cols > 0 && ext->first > cols) ++bad_extents;
        else if (max_col >= ext->first || max_row >= ext->second) ++bad_extents;
        else if (whole && (ext->first != max_col + 1 || ext->second != max_row + 1)) ++bad_extents;
      } else if (binding::known(at.grid_max_slot)) {
        ++bad_extents;
      }
    }
    if (!hidden(w)) {
      const auto [x, y] = screen_position(w);
      if (x == -1 && y == -1) ++unplaced;
      else { ++placed; if (x < -20000 || x > 20000 || y < -20000 || y > 20000) ++off_screen; }
    }
    for (Widget c : children(w)) walk(c, depth + 1);
  };
  walk(root(), 0);
  r.check(count > 10 && unnamed_class == 0, "widgets", std::to_string(count) + " walked, " + std::to_string(texts) +
                                                           " with text, " + std::to_string(unnamed_class) + " of no class");
  if (!binding::known(at.sprite_frame)) r.skipped("frames", "the binding has no frame");
  else r.check(frames > 0 && bad_frames == 0, "frames", std::to_string(frames) + " push buttons and icons with a frame, " +
                                                            std::to_string(bad_frames) + " out of range");
  if (!binding::known(at.sprite_allocator)) r.skipped("pictures", "the binding has no picture's allocator");
  else r.check(sprites > 0 && bad_sprites == 0 && allocator_name.find("Allocator") != std::string::npos, "pictures",
               std::to_string(sprites) + " pictures, " + std::to_string(bad_sprites) + " not naming " +
                   (allocator_name.empty() ? std::string("an allocator") : cut(allocator_name)));
  r.check(bad_pressed == 0, "pressed in", std::to_string(pressed) + " buttons with a pressed-in state, " +
                                            std::to_string(bad_pressed) + " not 0 or 1");
  if (!binding::known(at.widget_data)) r.skipped("widget data", "not bound");
  else r.check(with_data > 0 && held > 0 && bad_data == 0, "widget data", std::to_string(with_data) + " widgets with data, " +
                   std::to_string(held) + " contexts, " + std::to_string(overrides) + " with another parent for them, " +
                   std::to_string(bad_data) + " implausible");
  r.check(grids == 0 || bad_grids == 0, "grids", std::to_string(grids) + " grids, " + std::to_string(bad_grids) + " implausible");
  if (!binding::known(at.grid_max_slot)) r.skipped("grid extent", "not bound");
  else r.check(extents > 0 && bad_extents == 0, "grid extent", std::to_string(extents) + " grids' whole lists, " +
                                                                  std::to_string(bad_extents) + " short of what they built or implausible");
  if (!binding::known(at.grid_in_view_only)) r.skipped("grid in view only", "not bound");
  else r.check(bad_in_view == 0, "grid in view only", std::to_string(in_view) + " of " + std::to_string(grids) +
                                                          " build only what is in view, " + std::to_string(bad_in_view) + " not 0 or 1");
  if (placed == 0) r.skipped("screen positions", std::to_string(unplaced) + " unknown: not bound");
  else r.check(off_screen == 0 && unplaced == 0, "screen positions", std::to_string(placed) + " placed, " +
                                                                        std::to_string(off_screen) + " far off the screen, " +
                                                                        std::to_string(unplaced) + " unknown");
}

}  // namespace

std::string rowcheck() {
  Report r;
  r.out = "build: " + build::describe(build::read()) + "\n";
  if (!ready()) {
    r.check(false, "gui", "the GUI layer is not up");
  } else {
    localization(r);
    check_views(r);
    objects(r);
    text_engine(r);
    contexts(r);
    map_tables(r);
    activity_planner(r);
    widgets(r);
  }
  return r.out + std::to_string(r.pass) + " pass, " + std::to_string(r.fail) + " fail, " + std::to_string(r.skip) + " skip\n";
}

}  // namespace ck3::game
