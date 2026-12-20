// The Ledger (`ledger_window` in `middle`, game/gui/window_ledger.gui; Shift+F1, CLedgerWindow). The .gui file in
// build/research/ledger.md.
//
// From the picture: the title and Close; down the left side ten bookmarks, icons only (Ongoing Wars, Artifacts,
// Characters, Houses, Holdings, Counties, Titles, Rites, Cultures, Known killers); a toolbar (Toggle Filters, the
// list's size and name, which toggles the podium, "Sorted by: Longest" and the order); on most tabs a podium of the
// first three and tabs within the tab (Rich, Strong, Famed); a row of small icons over the list's columns, each
// sorting by its column; the list, one entry to a row: on the left what it is (a war's length, its casus belli and
// its two sides; a character's name), then numbers under the icons, a star (Add to Favorites), a few round buttons.
//
// The model: a stop for the header and the bookmarks; a stop for the tab's own controls as the window's rows read
// them; the list as a TABLE (core/graph_sheet.h): its headings the sort icons, named by the game's own words for
// what they sort (`sort_l_<the icon's name>`, as their tooltips say "Sort by" them), Enter on one sorting; a row
// per entry, its first cell the words left of the first heading (Enter does what clicking the entry does), then
// each number under the heading it stands under on screen, then the entry's buttons. The lists are long (42,303
// characters in the walk save) and the game builds only what is in view: the rows are the entries built, and the
// list is scrolled to keep focus in the middle of them (game::scroll_grid_centre), so Down and Up go on past them.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "app/app.h"
#include "app/item_nodes.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/graph_sheet.h"
#include "core/loc.h"
#include "core/message_builder.h"
#include "game/gui.h"
#include "game/record.h"
#include "game/scan.h"
#include "game/text.h"
#include "core/game_text.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

// A heading's slack: a cell's words centred under its icon start up to this far left or right of it.
constexpr int kSlack = 20;
// The most a line's words stand above or below one another (a number in a taller box).
constexpr int kLine = 10;

class LedgerScreen : public ModelledScreen {
 public:
  LedgerScreen() : ModelledScreen("ledger", "middle", "ledger_window"), rows_(*this, "lg:") { known_by({"CLedgerWindow"}); }

 protected:
  // where focus was while the filters were closed; keeps the focused entry in the middle of those built (asked
  // between renders: during one the navigator has no row)
  void on_update() override {
    if (!was_open_) back_ = focused_row();
    if (!game::is_widget(grid_) || count_ <= 0) return;
    const std::optional<core::ControlId> row = focused_row();
    if (!row) return;
    const std::string& key = row->structural_key().text();
    for (const auto& [prefix, index] : index_of_) {
      if (key.rfind(prefix, 0) != 0) continue;
      const bool near_end = index >= last_ - 1 && last_ < count_ - 1;
      const bool near_start = index <= first_ + 1 && first_ > 0;
      if ((near_end || near_start) && index != scrolled_to_) {
        game::scroll_grid_centre(grid_, index, count_);
        scrolled_to_ = index;
      }
      return;
    }
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    rows_.begin(surface, current_frame());
    grid_ = nullptr;
    count_ = 0;
    index_of_.clear();

    b.begin_stop("tabs");
    if (const Widget header = part(window, "header")) {
      rows_.add_part(b, header);
      b.note_reference(header);
    }
    std::string tab;
    for (Widget mark : game::all_where(window, [](Widget w) { return game::is_button(w) && Parts::optional(w, "tab_icon_texture"); })) {
      const std::string name = rows_.add_tip(b, mark);
      if (game::pressed_in(mark).value_or(false)) tab = name;
      b.note_reference(mark);
    }

    // the list showing (`gridbox`, one a tab; none while a list is empty: "Nothing found")
    const std::vector<Widget> grids = game::named_under(window, "gridbox");
    const Widget grid = grids.empty() ? nullptr : grids.front();
    const std::vector<Heading> heads = headings(window, grid);
    for (const Heading& h : heads) b.note_reference(h.widget);
    Widget list_area = grid;
    for (Widget p = grid ? game::parent(grid) : nullptr; p && p != window; p = game::parent(p))
      if (game::is_scroll_area(p)) { list_area = p; break; }
    if (list_area) b.note_reference(list_area);

    // the filters (Toggle Filters): a panel beside the window, a stop of its own with focus while it shows
    const Widget filters = part(window, "ledger_filter_window");
    const bool open = filters && !game::hidden(filters);
    if (filters) b.note_reference(filters);

    b.begin_stop("tools");
    // the sort: a dropdown with no caption ("Sorted by: Longest"), the order's button inside it
    Widget sort = nullptr, order = nullptr;
    order_ = nullptr;
    if (const Widget buttons = part(window, "sort_buttons")) {
      sort = part(buttons, "sort_options");
      order = sort ? part(sort, "sort_order") : nullptr;
      order_ = order;
      if (sort) b.note_reference(sort);
    }
    rows_.add_part(b, window);   // the toolbar, the podium, the tabs within the tab, the filters' check boxes
    if (sort) {
      game::Item item = rows_.item_of(sort);
      item.kind = game::Kind::Dropdown;
      rows_.add(b, item, game::speakable(game::localize("sort_by")));
    }
    if (order) rows_.add_tip(b, order);   // "Sort by: Descending"

    if (open) {
      b.begin_stop("filters");
      rows_.add_part(b, filters);
      if (!was_open_) focus_stop(core::Key("filters"));
    } else if (was_open_) {
      // closed (its Close, or Toggle Filters again): back where it was opened from
      if (back_) focus_row(*back_);
      else focus_stop(core::Key("tools"));
    }
    was_open_ = open;

    if (!grid) return;
    b.begin_stop("list");
    table(b, grid, heads, tab);
  }

 private:
  struct Heading { Widget widget = nullptr, button = nullptr; std::string name, label; int x = 0; };

  // The sort icons over the list: a widget named by what it sorts (the game sorts by the name: `sort_l_<name>` its
  // words), a button or a box around one, outside the list. In the order they stand, left to right.
  std::vector<Heading> headings(Widget window, Widget grid) {
    std::vector<Heading> out;
    const std::vector<Widget> found = game::all_where(window, [this, grid, window](Widget w) {
      if (w == window || (grid && game::is_under(w, grid))) return false;
      const std::string n = game::name(w);
      if (n.empty() || n == "expander") return false;
      if (!game::is_button(w) && !game::first_where(w, [w](Widget k) { return k != w && game::is_button(k); })) return false;
      return !sort_label(n).empty();
    });
    for (Widget w : found) {
      Heading h;
      h.widget = w;
      h.button = game::is_button(w) ? w : game::first_where(w, [w](Widget k) { return k != w && game::is_button(k); });
      h.name = game::name(w);
      h.label = sort_label(h.name);
      h.x = game::screen_position(w).first;
      out.push_back(h);
    }
    std::sort(out.begin(), out.end(), [](const Heading& a, const Heading& b) { return a.x < b.x; });
    return out;
  }

  // The game's words for what a sort icon of that name sorts (`sort_l_<name>`, its concepts made words), or empty.
  // Localization, not the game's state: kept.
  const std::string& sort_label(const std::string& name) {
    if (labels_generation_ != game::record::generation()) {   // a snapshot begun: ask the game again
      labels_.clear();
      labels_generation_ = game::record::generation();
    }
    auto it = labels_.find(name);
    if (it != labels_.end()) return it->second;
    std::string label;
    if (!game::localize("sort_l_" + name).empty())
      label = game::speakable(game::text::evaluate("[Localize('sort_l_" + name + "')]"));
    return labels_.emplace(name, label).first->second;
  }

  // The entry's own button: the entry itself (a war), else its first button, which fills it.
  static Widget press_of(Widget entry) {
    if (game::is_button(entry)) return entry;
    for (Widget k : game::shown_children(entry))
      if (game::is_button(k)) return k;
    return nullptr;
  }

  void table(core::GraphBuilder& b, Widget grid, const std::vector<Heading>& heads, const std::string& tab) {
    // the entries built, in the list's order (one column)
    std::vector<game::GridItem> items = game::grid_items(grid);
    std::sort(items.begin(), items.end(), [](const game::GridItem& a, const game::GridItem& c) {
      return a.row != c.row ? a.row < c.row : a.column < c.column;
    });
    const int columns = std::max(1, game::grid_columns(grid));
    const std::optional<std::pair<int, int>> extent = game::grid_extent(grid);
    grid_ = grid;
    count_ = extent ? extent->first * extent->second : 0;
    first_ = last_ = -1;

    std::vector<std::string> names;
    for (const Heading& h : heads) names.push_back(h.label);
    core::GraphSheet sheet(b, "lg:list:");
    sheet.region(tab, names);
    std::vector<core::NodeVtablePtr> head_nodes;
    head_nodes.push_back(controls::text([tab] { return tab; }));
    for (const Heading& h : heads) {
      if (!h.button) { head_nodes.push_back(nullptr); continue; }
      game::Item item = rows_.item_of(h.button);
      item.kind = game::Kind::Button;
      item.button = true;
      RowExtras extras;
      extras.tooltip_from = h.widget;
      core::NodeVtablePtr vt = rows_.row(item, h.label, extras);
      // sorted by it: its sort icon shows (a box of two icons, the order's arrow); then the order, in the order
      // button's words ("Sort by: Descending"), read when said, a frame after Enter sorts
      const Widget heading = h.widget;
      const std::string order_path = order_ ? game::path(rows_.surface().widget, order_) : std::string();
      const Widget order = order_;
      core::NodeAnnouncement sorted{[this, heading, order, order_path] {
        if (!game::is_widget(heading)) return std::string();
        const Widget icon = game::first_where(heading, [](Widget w) {
          if (game::class_name(w) != "CPdxGuiWidget") return false;
          const std::vector<Widget> kids = game::children(w);
          return kids.size() == 2 && game::class_name(kids[0]) == "CPdxGuiIcon" && game::class_name(kids[1]) == "CPdxGuiIcon";
        });
        if (!icon || !order || !game::is_widget(order)) return std::string();
        return rows_.nodes().tip_line(order_path, order, current_frame());
      }};
      sorted.live = true;
      vt->announcements.insert(vt->announcements.begin() + 1, sorted);
      head_nodes.push_back(vt);
    }
    if (!heads.empty()) sheet.headings(std::move(head_nodes));

    const std::string where = game::path(rows_.surface().widget, grid);
    for (const game::GridItem& gi : items) {
      if (!gi.widget || game::hidden(gi.widget)) continue;
      const int index = gi.row * columns + gi.column;
      if (first_ < 0 || index < first_) first_ = index;
      if (last_ < 0 || index > last_) last_ = index;
      entry(b, sheet, gi.widget, heads, where + "#" + std::to_string(index), index);
    }
    sheet.finish();
  }

  // A bare number on an entry's first line (a skill, an age, a place in the list), named by the tooltip of its own
  // box: the nearest of it and the boxes above it in the entry that has one ("Stewardship: 12", "1st in this list").
  std::string named(Widget t, const std::string& s, Widget e) {
    if (!core::is_number(s)) return s;
    int guard = 0;
    for (Widget p = t; p && p != e && guard < 4; p = game::parent(p), ++guard) {
      const std::string tip = rows_.nodes().tip_line(game::path(rows_.surface().widget, p), p, rows_.frame());
      if (tip.empty()) continue;
      return tip.find(s) != std::string::npos ? tip : tip + ": " + s;
    }
    return s;
  }

  void entry(core::GraphBuilder& b, core::GraphSheet& sheet, Widget e, const std::vector<Heading>& heads,
             const std::string& key, int index) {
    const Widget press = press_of(e);
    // The words. The entry's first line (its top) is what it is: a war's casus belli, sides and length; a
    // character's name, a skill, age and place. The numbers under it stand under the headings, at the same place
    // across (LIVE: to the pixel): each its heading's column; one left of every heading belongs to the first line.
    struct Text { Widget widget; std::string said; int x, y; };
    std::vector<Text> texts;
    int top = 0;
    for (Widget t : game::texts_under(e)) {
      std::string s = said(t);
      if (s.empty()) continue;
      bool in_coat = false;
      for (Widget p = game::parent(t); p && p != e; p = game::parent(p))
        if (game::is_portrait_or_coat(p)) { in_coat = true; break; }
      if (in_coat) continue;
      const auto [x, y] = game::screen_position(t);
      if (texts.empty() || y < top) top = y;
      texts.push_back({t, std::move(s), x, y});
    }
    // Which words stand under a heading: on an entry of two lines, those below the first; on one of a single line,
    // all. A word joins the heading nearest it when it is centred under it; else the heading left of it, when no
    // other word of the entry stands nearer that heading (a number at the right of a wide cell: a war's losses).
    // LIVE: centred words stand up to 15 pixels left of their icon, a wide cell's up to 74 right.
    bool two_lines = false;
    for (const Text& t : texts) two_lines = two_lines || t.y > top + kLine;
    std::vector<const Text*> under;
    std::vector<const Text*> first, loose;
    for (const Text& t : texts) {
      if (two_lines && t.y <= top + kLine) first.push_back(&t);
      else under.push_back(&t);
    }
    auto distance = [&heads](const Text* t, std::size_t i) { return std::abs(t->x - heads[i].x); };
    std::vector<int> column_of(under.size(), -1);
    // A holding's numbers do not stand under the headings: the game lays the holdings' headings out in a row of
    // their own, in another order (Tax, Loot, Levies, Empty Building Slots... over Tax, Loot, Levies, Prosperity,
    // Control, Popular Opinion), each number with an icon of its own over it. Each is named by its tooltip.
    const bool own_names = Parts::optional(e, "province_holding") != nullptr;   // the holdings' entries only
    for (std::size_t u = 0; u < under.size() && !own_names; ++u) {
      const Text* t = under[u];
      int nearest = -1, left = -1;
      for (std::size_t i = 0; i < heads.size(); ++i) {
        if (nearest < 0 || distance(t, i) < distance(t, static_cast<std::size_t>(nearest))) nearest = static_cast<int>(i);
        if (heads[i].x <= t->x + kSlack) left = static_cast<int>(i);
      }
      if (nearest >= 0 && distance(t, static_cast<std::size_t>(nearest)) <= kSlack) { column_of[u] = nearest; continue; }
      if (left < 0) continue;
      const bool nearer_one = std::any_of(under.begin(), under.end(), [&](const Text* o) {
        return o != t && distance(o, static_cast<std::size_t>(left)) < distance(t, static_cast<std::size_t>(left));
      });
      if (!nearer_one) column_of[u] = left;
    }
    std::vector<std::vector<std::string>> cells(heads.size());
    for (std::size_t u = 0; u < under.size(); ++u) {
      if (column_of[u] >= 0) cells[static_cast<std::size_t>(column_of[u])].push_back(under[u]->said);
      else if (two_lines) loose.push_back(under[u]);
      else first.push_back(under[u]);
    }
    std::stable_sort(first.begin(), first.end(), [](const Text* a, const Text* c) {
      const bool a_top = a->y <= c->y - kLine, c_top = c->y <= a->y - kLine;
      return a_top || (!c_top && a->x < c->x);
    });
    // its name: the first line's words (what a row is called when Up or Down crosses a column); its numbers,
    // each named, after
    core::MessageBuilder name;
    std::vector<std::string> numbers;
    for (const Text* t : first) {
      if (core::is_number(t->said)) numbers.push_back(named(t->widget, t->said, e));
      else name.list_item().fragment(t->said);
    }
    std::string label = name.build();
    const void* ref = &*keys_.insert(key).first;
    index_of_.emplace_back(std::format("lg:list:row{:x}c", reinterpret_cast<std::uintptr_t>(ref)), index);

    game::Item item = press ? rows_.item_of(press) : rows_.item_of(e);
    item.kind = game::Kind::Button;
    item.button = true;
    if (label.empty() && !numbers.empty()) { label = numbers.front(); numbers.erase(numbers.begin()); }
    core::NodeVtablePtr primary = rows_.row(item, label.empty() ? rows_.nodes().label(item, rows_.frame()) : label);
    for (std::size_t i = 0; i < numbers.size(); ++i) {
      const std::string n = numbers[i];
      primary->announcements.insert(primary->announcements.begin() + 1 + static_cast<std::ptrdiff_t>(i),
                                    core::NodeAnnouncement([n] { return n; }));
    }
    std::vector<std::pair<int, core::NodeVtablePtr>> row;
    int c = 1;
    for (const std::vector<std::string>& words : cells) {
      if (!words.empty()) {
        core::MessageBuilder m;
        for (const std::string& w : words) m.list_item().fragment(w);
        const std::string s = m.build();
        row.emplace_back(c, controls::text([s] { return s; }));
      }
      ++c;
    }
    // the words under no heading (a county's districts), each named by its tooltip
    for (const Text* t : loose) {
      const std::string w = named(t->widget, t->said, e);
      row.emplace_back(c++, controls::text([w] { return w; }));
    }
    // the entry's buttons (Add to Favorites, Reforge, Destroy...), icons named by their tooltips: cells after the
    // columns (a button around words is not one of them: its words are read above)
    std::vector<Widget> taken;
    std::string last_button;   // a holy site's artifact: its site's button twice
    for (Widget k : game::every_where(e, [e, press](Widget w) {
           return w != e && w != press && game::is_button(w) && !game::is_portrait_or_coat(w) && game::texts_under(w).empty();
         })) {
      if (std::any_of(taken.begin(), taken.end(), [k](Widget t) { return game::is_under(k, t); })) continue;
      bool in_coat = false;
      for (Widget p = game::parent(k); p && p != e; p = game::parent(p))
        if (game::is_portrait_or_coat(p)) { in_coat = true; break; }
      if (in_coat) continue;
      game::Item bi = rows_.item_of(k);
      const std::string l = rows_.nodes().label(bi, rows_.frame());
      if (l.empty() || l == last_button) continue;
      last_button = l;
      taken.push_back(k);
      row.emplace_back(c++, rows_.row(bi, l));
    }
    sheet.row_at(primary, ref, std::move(row));
    b.note_reference(e);
  }

  WindowRows rows_;
  std::unordered_map<std::string, std::string> labels_;   // a sort icon's name: the game's words for it
  int labels_generation_ = -1;
  std::unordered_set<std::string> keys_;                  // the rows' identities: the list's place and the entry's index
  std::vector<std::pair<std::string, int>> index_of_;     // a row's key's start: its entry's index (this render)
  Widget grid_ = nullptr;                                 // kept for on_update: checked with is_widget there
  int count_ = 0, first_ = -1, last_ = -1, scrolled_to_ = -1;
  Widget order_ = nullptr;                                // the sort order's button (this render; checked when said)
  bool was_open_ = false;                                 // the filters showed at the last render
  std::optional<core::ControlId> back_;                   // the row focus was on when the filters opened
};

}  // namespace

void register_ledger(core::ScreenManager& screens) { screens.register_screen(std::make_unique<LedgerScreen>()); }

}  // namespace ck3::app
