#include "app/character_table.h"
#include "app/modelled_screen.h"
#include "game/record.h"

#include <format>

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <set>

#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/graph_sheet.h"
#include "core/loc.h"
#include "game/character_list.h"
#include "game/text.h"

namespace ck3::app {
namespace {

namespace controls = core::controls;
namespace lists = game::character_list;
using game::Widget;

// The columns, in the order the list's entry shows its parts. Headings are the game's own words; each value is an
// expression of the game's text engine with CHARACTER bound to the row's character, or the list's own opinion.
enum class Value { Expression, Opinion, Traits, Death };
struct ColumnDef {
  const char* heading;       // the game's localization key
  const char* expression;    // for Value::Expression
  Value value;
  const char* sort_button;   // the .gui name of the list's button that sorts by this column, or null
  const char* sort_option;   // the key of the list's sort dropdown option for this column (the game's own, from
                             // CCharacterSelectionList::AddBasicSortOptions), or null; used when the list has it
};
constexpr ColumnDef kName{"SORT_NAME", "[CHARACTER.GetUINameNoTooltip]", Value::Expression, nullptr, "SORT_NAME"};
constexpr ColumnDef kColumns[] = {
    {"sort_l_age", "[CHARACTER.GetAge]", Value::Expression, nullptr, "CHARACTER_SORT_AGE"},
    {"relation_filter", "[CHARACTER.GetRelationToString( GetPlayer )]", Value::Expression, nullptr, nullptr},
    {"game_concept_opinion", nullptr, Value::Opinion, nullptr, "SORT_OPINION"},
    {"diplomacy", "[CHARACTER.GetSkill( 'diplomacy' )]", Value::Expression, "skill_diplomacy", "diplomacy"},
    {"martial", "[CHARACTER.GetSkill( 'martial' )]", Value::Expression, "skill_martial", "martial"},
    {"stewardship", "[CHARACTER.GetSkill( 'stewardship' )]", Value::Expression, "skill_stewardship", "stewardship"},
    {"intrigue", "[CHARACTER.GetSkill( 'intrigue' )]", Value::Expression, "skill_intrigue", "intrigue"},
    {"learning", "[CHARACTER.GetSkill( 'learning' )]", Value::Expression, "skill_learning", "learning"},
    {"prowess", "[CHARACTER.GetSkill( 'prowess' )]", Value::Expression, nullptr, "prowess"},
    {"game_concept_faith", "[CHARACTER.GetFaith.GetNameNoTooltip]", Value::Expression, nullptr, nullptr},
    {"game_concept_culture", "[CHARACTER.GetCulture.GetNameNoTooltip]", Value::Expression, nullptr, nullptr},
    {"game_concept_house", "[CHARACTER.GetHouse.GetNameNoTooltip]", Value::Expression, nullptr, nullptr},
    {"game_concept_traits", nullptr, Value::Traits, nullptr, nullptr},
};
constexpr int kColumnCount = static_cast<int>(sizeof kColumns / sizeof kColumns[0]);
// A kill list (gui/window_kill_list.gui) hides age, relation and opinion and shows how each died instead: its
// columns, the first being that (sorted by the list's "Death Date").
constexpr ColumnDef kKillColumns[] = {
    {"DEATH_DATE", nullptr, Value::Death, nullptr, "DEATH_DATE"},
    kColumns[3], kColumns[4], kColumns[5], kColumns[6], kColumns[7], kColumns[8],
    kColumns[9], kColumns[10], kColumns[11], kColumns[12],
};
constexpr int kKillColumnCount = static_cast<int>(sizeof kKillColumns / sizeof kKillColumns[0]);

// A localization key's text with the keys it names (`$CHARACTER_DEAD_TOOLTIP_DATE_INFO$`) put in, as the game does.
std::string with_references(const std::string& key, int depth = 0) {
  std::string text = game::localize(key);
  if (depth > 4) return text;
  std::string out;
  for (std::size_t i = 0; i < text.size();) {
    const std::size_t open = text.find('$', i);
    const std::size_t close = open == std::string::npos ? open : text.find('$', open + 1);
    if (close == std::string::npos) { out += text.substr(i); break; }
    out += text.substr(i, open - i);
    const std::string name = text.substr(open + 1, close - open - 1);
    const bool is_key = !name.empty() && name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos;
    out += is_key ? with_references(name, depth + 1) : text.substr(open, close - open + 1);
    i = close + 1;
  }
  return out;
}

const ColumnDef& column_def(bool kills, int column) {
  if (column == 0) return kName;
  return kills ? kKillColumns[column - 1] : kColumns[column - 1];
}
int column_count(bool kills) { return kills ? kKillColumnCount : kColumnCount; }
// Read after the name as the row's whole readout, down the first column: age, relation, opinion; how they died.
std::vector<int> readout(bool kills) { return kills ? std::vector<int>{1} : std::vector<int>{1, 2, 3}; }

// A row's identity in the sheet: the character's id, made into a reference that is never null.
const void* row_ref(std::uint32_t id) {
  return reinterpret_cast<const void*>(static_cast<std::uintptr_t>(id) | (std::uintptr_t{1} << 40));
}

// The skill sort button is sorting the list when the arrow inside it shows: the last icon among the button's own
// children (lists.gui, `hbox_list_sort_buttons`: the skill's picture first, then `skillitem_sort_icon`, visible while
// `IsSortingBySkill`).
bool sorting_by(Widget button) {
  Widget last = nullptr;
  for (Widget k : game::children(button))
    if (game::class_name(k) == "CPdxGuiIcon") last = k;
  return last && !game::hidden(last);
}

}  // namespace

CharacterTable::CharacterTable(core::Screen& screen) : screen_(screen), nodes_(screen) {}

CharacterTable::~CharacterTable() = default;

std::vector<CharacterTable::Found> CharacterTable::find(Widget w) {
  std::vector<Found> out;
  if (!lists::available() || !w) return out;
  // depth first, the game's order; a grid's own entries are not searched (a list inside a list's entry is not one)
  const std::vector<Widget> grids =
      game::all_where(w, [](Widget x) { return game::is_grid(x) && lists::is_character_grid(x); }, 60);
  for (Widget grid : grids) {
    // The list's part of the window: the nearest box above the grid that also holds the list's sort order button
    // (lists.gui, `hbox_list_sort_buttons`); without one, the scrolling area around the grid.
    Widget scroll = nullptr, area = nullptr;
    int guard = 0;
    for (Widget p = game::parent(grid); p && guard < 12; p = game::parent(p), guard++) {
      if (!scroll && game::is_scroll_area(p)) scroll = p;
      if (game::find(p, "sort_order")) { area = p; break; }   // lint: any (a test: which box is the list's)
      if (p == w) break;
    }
    const bool standard = area != nullptr;
    if (!area) area = scroll ? scroll : grid;
    // The count under the list ("468 of 521 Characters", lists.gui `character_count`) is a little outside the area.
    Widget count = nullptr;
    guard = 0;
    for (Widget p = area; p && guard < 3 && !count; p = game::parent(p), guard++) {
      count = game::find(p, "character_count");   // lint: any (a list may have none)
      if (p == w) break;
    }
    // The filter window: the list's window with a preset delete button (window_character_filter), when shown. Under
    // the list's part (Arrange Marriage), or a window of its own beside it in the window that has the list (the
    // character window's court_character_filter_window: seen 2026-11-21, it was not found under the tab and the
    // filters never opened as a dialog there).
    const auto is_filters = [](Widget scope) {
      return [scope](Widget x) {
        return x != scope && game::is_window(x) && game::find(x, "delete_selected_preset") != nullptr;   // lint: any (a test)
      };
    };
    Widget filters = game::first_where(w, is_filters(w));
    if (!filters) {
      Widget window = w;
      while (window && !game::is_window(window)) window = game::parent(window);
      if (window && window != w) filters = game::first_where(window, is_filters(window));
    }
    out.push_back({area, grid, count, filters, standard});
  }
  return out;
}

bool CharacterTable::under(const Found& f, Widget w) {
  return (f.area && game::is_under(w, f.area)) || (f.count && game::is_under(w, f.count)) ||
         (f.filters && game::is_under(w, f.filters));
}

namespace {

// The list's filter window, read as a dialog over the window that has the list (the user, 2026-11-20: "you click
// it, set it, hit close, like a dialog on a web page"). It opens when the game shows the window (the list's filter
// button) and closes when the game hides it again (its Close, or Escape, which presses that Close); focus goes back
// to where it was. Its rows in the game's order: the saved presets, the text search, then each group of filters
// under the group's name (a group the game folds is unfolded, once: a few groups of a few filters need no folding
// of the mod's own), and Close.
class FiltersScreen : public core::Screen {
 public:
  FiltersScreen(game::Surface surface, std::string path) : surface_(std::move(surface)), path_(std::move(path)) {}
  std::string_view key() const override { return "character_filters"; }
  bool is_active() override { return false; }
  bool wrap() const override { return true; }
  std::string screen_name() const override { return game::speakable(game::localize("CHARACTER_LIST_FILTERS")); }
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [this] {
      const Widget w = window();
      if (const Widget close = w ? game::find(w, "button_close") : nullptr) game::click(close);   // lint: any (on Escape; build() expects it)
    }}};
  }
  void on_update() override {
    if (!window() && parent()) parent()->remove_child();   // the game hid it
  }

  // The filter window, while it shows.
  Widget window() const {
    if (!game::is_widget(surface_.widget)) return nullptr;
    const Widget w = game::resolve(surface_.widget, path_);
    return w && !game::hidden(w) && game::is_window(w) ? w : nullptr;
  }

  // Through build_checked (modelled_screen.h): a part of the filter window gone is said in a first row.
  void build(core::GraphBuilder& b) override { build_checked(b, parts_, key(), [this, &b] { model(b); }); }

  void model(core::GraphBuilder& b) {
    const Widget w = window();
    if (!w) return;
    parts_.expect(w, "button_close");   // what Escape presses
    b.begin_stop("filters");
    std::vector<game::Item> items = game::items(w);
    for (game::Item& item : items) item.key = path_ + item.key;
    const int frame = current_frame();
    // The search field says what it searches (its tooltip is on the box around it); the preset list is named by
    // the game's own heading for presets. The window's title is the screen's name, not a caption.
    const std::string tip = game::localize("CHARACTER_LIST_TEXT_FILTER_TOOLTIP");
    const std::string search = game::speakable(tip.substr(0, tip.find('\n')));
    const std::string presets = game::speakable(game::localize("CHARACTER_LIST_FILTER_PRESET_SAVED_PRESETS"));
    const std::string title = screen_name();
    bool titled = false;
    Widget close = nullptr, group_now = nullptr;
    bool in_group = false;
    for (std::size_t i = 0; i < items.size(); ++i) {
      const game::Item& item = items[i];
      const std::string name = game::name(item.widget);
      if (in_group && !game::is_under(item.widget, group_now)) {   // past the group (Reset to Defaults)
        b.pop_context();
        b.set_region(core::Key("filters:after"));
        in_group = false;
      }
      if (name == "button_close") { close = item.widget; continue; }   // last
      if (!titled && item.kind == game::Kind::Text && item.label == title) { titled = true; continue; }
      if (item.kind == game::Kind::Text && name == "label") continue;    // a group's name: its context
      if (name == "show") {
        // A group: its name is the text beside its button. The game folds the group with the button: unfolded
        // at once, once (CALLS THE ENGINE).
        const Widget group = game::parent(game::parent(item.widget));
        const Widget label = parts_.find(group, "label");
        bool open = false;
        for (Widget k : game::shown_children(group))
          if (!game::is_under(item.widget, k) && (!label || !game::is_under(label, k))) open = true;
        if (!open) {
          if (unfolding_.insert(item.key).second) game::click(item.widget);
        } else {
          unfolding_.erase(item.key);
        }
        if (in_group) b.pop_context();
        b.set_region(core::Key("filters:" + item.key));
        b.push_context(label ? game::speakable(game::raw_text(label)) : std::string());
        in_group = true;
        group_now = group;
        continue;
      }
      if (captions::is_caption(items, i) && !(i + 1 < items.size() && items[i].label == title)) continue;
      std::string said = nodes_.label(items, i, frame);
      if (item.kind == game::Kind::Edit && said.empty()) said = search;
      if (item.kind == game::Kind::Dropdown && !in_group && (said.empty() || said == title)) said = presets;
      RowExtras extras;
      if (item.kind == game::Kind::Edit && tip.find('\n') != std::string::npos)
        extras.description = game::speakable(tip.substr(tip.find('\n') + 1));
      if (!said.empty()) b.add_item(ItemNodes::id(item, "filters:"), nodes_.node(surface_, item, said, extras));
    }
    if (in_group) b.pop_context();
    if (close) {
      b.set_region(core::Key("filters:close"));
      const game::Item item = game::describe(close, game::path(surface_.widget, close));
      b.add_item(ItemNodes::id(item, "filters:"), nodes_.node(surface_, item, nodes_.label(item, frame)));
    }
  }

 private:
  game::Surface surface_;
  std::string path_;
  ItemNodes nodes_{*this};
  Parts parts_;
  std::set<std::string> unfolding_;   // groups folded in the game whose button has been clicked
};

}  // namespace

void CharacterTable::update() {
  if (filters_path_.empty() || screen_.active_child() || !game::is_widget(surface_.widget)) return;
  const Widget w = game::resolve(surface_.widget, filters_path_);
  if (w && !game::hidden(w)) screen_.push_child(std::make_unique<FiltersScreen>(surface_, filters_path_));
}

Widget CharacterTable::area_now() const {
  if (!game::is_widget(surface_.widget)) return nullptr;
  return area_path_.empty() ? surface_.widget : game::resolve(surface_.widget, area_path_);
}

Widget CharacterTable::grid_now() const {
  if (!game::is_widget(surface_.widget) || grid_path_.empty()) return nullptr;
  const Widget g = game::resolve(surface_.widget, grid_path_);
  return g && game::is_grid(g) ? g : nullptr;
}

// The widget the grid has built for this character's entry, or null when it is not in view.
Widget CharacterTable::built(std::uint32_t id) const {
  const Widget grid = grid_now();
  if (!grid) return nullptr;
  const auto it = std::find(ids_.begin(), ids_.end(), id);
  if (it == ids_.end()) return nullptr;
  const int index = static_cast<int>(it - ids_.begin());
  const int columns = std::max(1, game::grid_columns(grid));
  for (const game::GridItem& gi : game::grid_items(grid))
    if (gi.row * columns + gi.column == index) return gi.widget;
  return nullptr;
}

void CharacterTable::scroll_to(std::uint32_t id) const {
  const Widget grid = grid_now();
  const auto it = std::find(ids_.begin(), ids_.end(), id);
  if (grid && it != ids_.end())
    game::scroll_grid_to(grid, static_cast<int>(it - ids_.begin()), static_cast<int>(ids_.size()));
}

// An entry's own action, beside the character (a council seat's candidates: Assign, Swap, Reassign, Recruit): a
// button with words of its own, none of them the character's name, that is no portrait or coat of arms.
static Widget action_button(Widget entry, const std::string& name) {
  if (!entry || name.empty()) return nullptr;
  // Every button, outer before inner: the entry may be a button around the whole of it (its words have the name).
  const auto buttons = game::every_where(entry, [](Widget w) { return game::is_button(w); });
  for (Widget button : buttons) {
    if (game::is_portrait_or_coat(button)) continue;
    const std::vector<Widget> texts = game::texts_under(button);
    bool words = false, named = false;
    for (Widget t : texts) {
      const std::string said = game::speakable(game::raw_text(t));
      if (said == name) named = true;
      else if (!said.empty() && !core::is_number(said)) words = true;
    }
    if (words && !named) return button;
  }
  return nullptr;
}

std::string CharacterTable::action(std::uint32_t id) {
  const Widget w = action_button(built(id), cell(id, 0));
  return w ? game::speakable(game::raw_text(game::texts_under(w).front())) : std::string();
}

bool CharacterTable::action_enabled(std::uint32_t id) {
  const Widget w = action_button(built(id), cell(id, 0));
  return !w || !game::disabled(w);
}

// Enter, Backspace or Space on a row, through the entry's own widgets: its portrait and its main button. An entry
// out of view is scrolled to first, and the key acted on once the game has built it (emit()).
void CharacterTable::act(std::uint32_t id, int how) {
  const Widget entry = built(id);
  if (!entry) {
    scroll_to(id);
    pending_ = {id, how, true};
    return;
  }
  pending_ = {};
  // The entry's main button is the one around the character's name (Arrange Marriage: choosing them); an entry
  // without one opens the character through its portrait (a court).
  Widget portrait = nullptr, main = nullptr;
  const std::string name = cell(id, 0);
  for (const game::Item& item : game::items(entry)) {
    if (!item.button) continue;
    if (!portrait && game::is_portrait(item.widget)) { portrait = item.widget; continue; }
    if (main || item.disabled || name.empty()) continue;
    if (game::first_where(item.widget, [&name](Widget w) {
          return game::is_text(w) && game::speakable(game::raw_text(w)) == name;
        }))
      main = item.widget;
  }
  if (how >= 3) {   // the entry's own action: Enter presses it, Space its tooltip
    const Widget w = action_button(entry, name);
    if (w && how == 3) game::click(w);
    else if (w) ItemNodes::open_tooltip(screen_, w, entry);
  } else if (how == 0) {
    if (Widget w = main ? main : portrait) game::click(w);
  } else if (how == 1) {
    if (Widget w = portrait ? portrait : main) game::right_click(w);
  } else {
    ItemNodes::open_tooltip(screen_, portrait ? portrait : entry, entry);
  }
}

std::optional<core::ControlId> CharacterTable::first_row() const {
  if (ids_.empty()) return std::nullopt;
  // GraphSheet's key for a row with a reference (graph_sheet.cpp, emit_cell): the sheet's key, "row", the reference
  // in hex, "c0" for the first column
  return core::ControlId::structural(
      core::Key(std::format("{}row{:x}c0", key_, reinterpret_cast<std::uintptr_t>(row_ref(ids_.front())))));
}

// What a cell says, asked of the game at most once a second (a cache's lifetime, not a wait).
std::string CharacterTable::cell(std::uint32_t id, int column) {
  const auto now = std::chrono::steady_clock::now();
  const auto key = std::make_pair(id, column);
  // About a second, each cell a little longer or shorter, so a list's cells are not all asked again in one frame.
  const auto lifetime = std::chrono::milliseconds(800 + (id * 7 + static_cast<unsigned>(column) * 13) % 400);
  if (const auto it = cache_.find(key);
      it != cache_.end() && now - it->second.at < lifetime && it->second.generation == game::record::generation())
    return it->second.text;
  if (cache_.size() > 4000) cache_.clear();
  const ColumnDef& def = column_def(kills_, column);
  std::string out;
  if (def.value == Value::Death) {
    // How they died ("Was slain in battle on 7 December, 1063 at age 61 (born ...)"), the list's own words for it
    if (death_text_.empty()) death_text_ = with_references("CHARACTER_DEAD_TOOLTIP_HIDE_KILLER");
    game::text::Locked lock;
    if (const void* character = lists::character(id))
      out = game::speakable(game::text::evaluate_for(character, death_text_, "Character"));
  } else if (def.value == Value::Opinion) {
    if (const std::optional<int> o = lists::opinion(grid_now(), id)) out = (*o > 0 ? "+" : "") + std::to_string(*o);
  } else if (def.value == Value::Traits) {
    for (const std::string& name : lists::traits(grid_now(), id)) {
      const std::string said = game::speakable(name);
      if (!said.empty()) out += (out.empty() ? "" : loc::current().punctuation().list) + said;
    }
  } else {
    game::text::Locked lock;
    if (const void* character = lists::character(id)) out = game::speakable(game::text::evaluate_for(character, def.expression));
  }
  cache_[key] = {out, now, game::record::generation()};
  return out;
}

void CharacterTable::emit(core::GraphBuilder& b, const game::Surface& surface, const Found& f, const std::string& key,
                          const std::string& title, Parts* parts) {
  // A standard list's header has its skills' sort buttons, hidden or shown (every snapshot of the character window:
  // under each of its lists): the headings below sort with them. (Its sort dropdown is not looked for by name: the
  // header's first dropdown is it, sort_dropdown().)
  if (parts && f.standard) {
    for (int c = 1; c <= column_count(false); ++c)
      if (const char* button = column_def(false, c).sort_button) parts->expect(f.area, button);
  }
  surface_ = surface;
  key_ = key + ":";
  const std::string window = surface.widget ? game::name(surface.widget) : std::string();
  kills_ = window == "kill_list" || window == "artifact_kill_list";
  area_path_ = f.area == surface.widget ? std::string() : game::path(surface.widget, f.area);
  grid_path_ = game::path(surface.widget, f.grid);
  filters_path_ = f.filters ? game::path(surface.widget, f.filters) : std::string();
  ids_.clear();
  for (const lists::Entry& e : lists::entries(f.grid)) ids_.push_back(e.id);
  if (pending_.set) {
    if (std::find(ids_.begin(), ids_.end(), pending_.id) == ids_.end()) pending_ = {};
    else if (built(pending_.id)) act(pending_.id, pending_.how);
  }
  if (pending_sort_ >= 0) sort_step(f.area);

  // The list's own controls: what the area holds outside the scrolling list and the skill buttons (those are the
  // headings), in the game's order. A text after the list (the count) names the table instead.
  const Widget scroll = [&] {
    for (Widget p = game::parent(f.grid); p && p != f.area; p = game::parent(p))
      if (game::is_scroll_area(p)) return p;
    return f.grid;
  }();
  b.note_reference(scroll);   // the list: read from its data, one row per character
  b.note_reference(f.filters);   // the filter window: a screen of its own over the window (FiltersScreen)
  std::vector<game::Item> items = game::items(f.area);
  const std::string base = game::path(surface.widget, f.area);
  std::vector<game::Item> before;
  std::string count;
  bool seen_list = false;
  for (game::Item& item : items) {
    if (game::is_under(item.widget, scroll)) { seen_list = true; continue; }
    if (game::name(item.widget).rfind("skill_", 0) == 0) { b.note_reference(item.widget); continue; }   // the headings
    if (seen_list && item.kind == game::Kind::Text) { if (count.empty()) count = item.label; continue; }
    item.key = base + item.key;
    before.push_back(item);
  }
  const int frame = current_frame();
  b.set_region(core::Key(key_ + "controls"));
  for (std::size_t i = 0; i < before.size(); ++i) {
    if (captions::is_caption(before, i)) continue;
    const std::string label = nodes_.label(before, i, frame);
    if (!label.empty()) b.add_item(ItemNodes::id(before[i], key_), nodes_.node(surface, before[i], label));
  }

  // The table.
  core::GraphSheet sheet(b, key_);
  sheet.follow_row_refs = false;   // a row's identity is its character's id, kept in its key
  std::vector<std::string> headings;
  for (int c = 1; c <= column_count(kills_); ++c) headings.push_back(game::speakable(game::localize(column_def(kills_, c).heading)));
  if (count.empty() && f.count && game::is_text(f.count)) count = game::speakable(game::raw_text(f.count));
  if (count.empty()) count = title;
  // A list whose entries have an action of their own (a council seat's: Assign) has it as a last column, with no
  // heading: the cell says the action.
  actions_ = false;
  const int grid_columns = std::max(1, game::grid_columns(f.grid));
  for (const game::GridItem& gi : game::grid_items(f.grid)) {
    const std::size_t index = static_cast<std::size_t>(gi.row * grid_columns + gi.column);
    if (index < ids_.size() && action_button(gi.widget, cell(ids_[index], 0))) { actions_ = true; break; }
  }
  if (actions_) headings.push_back(std::string());
  sheet.region(count, headings);
  std::vector<core::NodeVtablePtr> heads;
  // The list's sort options, by key, in its dropdown's order: a column the dropdown can sort by is a heading that
  // sorts (the skills have buttons of their own as well, which are used).
  const std::vector<std::string> options = lists::sort_keys(f.grid);
  for (int c = 0; c <= column_count(kills_); ++c) {
    const std::string heading = c == 0 ? game::speakable(game::localize(kName.heading)) : headings[static_cast<std::size_t>(c) - 1];
    const ColumnDef& def = column_def(kills_, c);
    const std::string button = def.sort_button && game::find(f.area, def.sort_button) ? def.sort_button : "";   // lint: any (a test: which columns sort; emit() expects them)
    int option = -1;
    if (button.empty() && def.sort_option)
      for (std::size_t i = 0; i < options.size(); ++i)
        if (options[i] == def.sort_option) option = static_cast<int>(i);
    if (button.empty() && option < 0) {
      heads.push_back(controls::text([heading] { return heading; }));
      continue;
    }
    const std::string option_name = option >= 0 ? game::speakable(game::localize(options[static_cast<std::size_t>(option)])) : "";
    auto vt = controls::button([heading] { return heading; }, [this, button, option, option_name] {
      const Widget area = area_now();
      if (!area) return;
      if (!button.empty()) {
        if (const Widget w = game::find(area, button)) game::click(w);   // lint: any (on Enter; emit() expects it)
      } else if (sorted_by_option(option_name)) {
        // sorted by it already: the other order, through the game's own order button
        if (const Widget order = game::find(area, "sort_order")) game::click(order);   // lint: any (on Enter)
      } else {
        pending_sort_ = option;   // the game's dropdown, opened and picked over the next frames (emit())
      }
      nodes_.refresh_after_press(key_ + "order");
    });
    // How the list is sorted, when by this column: watched while focused, so Enter's sort is heard once the game
    // shows it (a frame later).
    core::NodeAnnouncement sorted{[this, button, option_name] {
      const Widget area = area_now();
      if (!area) return std::string();
      const Widget w = button.empty() ? nullptr : game::find(area, button);   // lint: any (when spoken; emit() expects it)
      if (button.empty() ? !sorted_by_option(option_name) : (!w || !sorting_by(w))) return std::string();
      const Widget order = game::find(area, "sort_order");   // lint: any (when spoken)
      // the order's tooltip is asked again once the game has shown the new sort: until then it says the old one
      if (!order || pending_sort_ >= 0 || nodes_.refreshing(key_ + "order")) return std::string();
      return nodes_.tip_line(key_ + "order", order, current_frame());
    }};
    sorted.live = true;
    sorted.urgent = true;
    vt->announcements.push_back(sorted);
    heads.push_back(vt);
  }
  if (actions_) heads.push_back(nullptr);
  sheet.headings(std::move(heads));

  for (const std::uint32_t id : ids_) {
    auto name = [this, id] { return cell(id, 0); };
    auto primary = controls::button(name, [this, id] { act(id, 0); });
    for (const int c : readout(kills_)) primary->announcements.push_back(core::NodeAnnouncement{[this, id, c] { return cell(id, c); }});
    primary->on_secondary = [this, id] { act(id, 1); };
    primary->on_tooltip = [this, id] { act(id, 2); };
    primary->on_reveal = [this, id] { scroll_to(id); };   // the game's list follows focus, built or not
    primary->search_text = name;
    std::vector<std::pair<int, core::NodeVtablePtr>> cells;
    for (int c = 1; c <= column_count(kills_); ++c) {
      auto vt = controls::text([this, id, c] {
        const std::string v = cell(id, c);
        return v.empty() ? loc::text("value.blank") : v;
      });
      vt->search_text = name;   // type-ahead matches the row's name from any cell
      cells.emplace_back(c, vt);
    }
    if (actions_) {
      auto vt = controls::button([this, id] {
        const std::string v = action(id);   // an entry out of view has its action once the list scrolls to it
        return v.empty() ? loc::text("value.blank") : v;
      }, [this, id] { act(id, 3); },
                                 [this, id] { return action_enabled(id); });
      vt->on_tooltip = [this, id] { act(id, 4); };
      vt->search_text = name;
      cells.emplace_back(column_count(kills_) + 1, vt);
    }
    sheet.row_at(primary, row_ref(id), std::move(cells));
  }
  sheet.finish();
  b.set_region(core::Key(key_ + "after"));
}

// The sort dropdown of the list's area (lists.gui `dropdown_sort_characterlist`, named sort_options).
static Widget sort_dropdown(Widget area) {
  const Widget named = area ? game::find(area, "sort_options") : nullptr;   // lint: any (by name when it has one, else the area's first dropdown)
  if (named && game::is_dropdown(named)) return named;
  return area ? game::first_where(area, [](Widget w) { return game::is_dropdown(w); }) : nullptr;
}

bool CharacterTable::sorted_by_option(const std::string& name) const {
  const Widget dd = sort_dropdown(area_now());
  return dd && !name.empty() && game::dropdown_value(dd) == name;
}

// A heading's sort through the game's dropdown, a step a render: CALLS THE ENGINE. Open it; once its rows exist (a
// frame later), pick the option, which closes it.
void CharacterTable::sort_step(Widget area) {
  const Widget dd = sort_dropdown(area);
  if (!dd || game::disabled(dd)) { pending_sort_ = -1; return; }
  if (!game::dropdown_expanded(dd)) {
    if (sort_opened_) { pending_sort_ = -1; sort_opened_ = false; return; }   // closed by someone else meanwhile
    game::toggle_dropdown(dd);
    sort_opened_ = true;
    return;
  }
  if (static_cast<int>(game::dropdown_options(dd).size()) <= pending_sort_) return;   // rows not made yet
  game::dropdown_pick(dd, pending_sort_);
  pending_sort_ = -1;
  sort_opened_ = false;
  nodes_.refresh_after_press(key_ + "order");
}

}  // namespace ck3::app
