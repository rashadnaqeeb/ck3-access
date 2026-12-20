// A market (`trade_market_window` in `middle`, game/gui/window_trade_market.gui with gui/shared/trade_needs.gui;
// CTradeMarketWindow; opened from a market's button: the Realm window's Domain, a county's view, the map).
//
// From the picture: the header (the market's name, Go to, Close); the good picked (its name, "Surplus" or "Deficit"
// and how much, its price; the tabs Needs, Buying and Selling and what each shows: the holdings with their needs,
// or the share of the trade and the traders), or a line asking to pick one; then the goods: under "Basic Trade Good
// Balances" and "Trade Good Balances" (two round buttons choosing balances or tradable amounts), each category of
// goods an icon with its unmet need, beside its goods, each an icon with its balance (no name on screen: a good's
// name is in its tooltip, and the category's in the category's), the goods alone in a category under "Misc.";
// then the owner (portrait, name, capital, interactions, the market's modifiers), three buttons that open the
// market's Trade Posts, Profit Routes and Distribution Routes in a panel over the window, the prosperity and the toll.
//
// The model: a stop for the header; one for the good picked (the window's rows); one for the goods, each category a
// region named by its tooltip's first line and its need, each good a row named by its tooltip's first line (its
// name, or "Cattle Surplus: 51" when the market has a balance for it); one for the owner and the market; the panel
// open, a stop of its own with focus while it shows.
#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "app/app.h"
#include "app/item_nodes.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/graph_sheet.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "game/gui.h"
#include "game/scan.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

bool is_flow(Widget w) { return game::class_name(w) == "CPdxGuiFlowContainer"; }

// A box of goods: a flow container of buttons (each a good), not inside a button (a good's own content).
bool is_goods(Widget w) {
  if (!is_flow(w)) return false;
  const std::vector<Widget> kids = game::shown_children(w);
  if (kids.empty()) return false;
  for (Widget k : kids)
    if (!game::is_button(k)) return false;
  for (Widget p = game::parent(w); p; p = game::parent(p))
    if (game::is_button(p)) return false;
  return true;
}

class TradeMarketScreen : public ModelledScreen {
 public:
  TradeMarketScreen() : ModelledScreen("trade_market", "middle", "trade_market_window"), rows_(*this, "tm:") {
    known_by({"CTradeMarketWindow"});
  }

 protected:
  void on_update() override {
    if (!was_open_) back_ = focused_row();
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget content = essential(window, "main_content");
    if (!content) return;
    const Widget grid = essential(content, "market_balances_tutorial_uses_this");
    if (!grid) return;
    rows_.begin(surface, current_frame());
    const Widget header = part(content, "market_header");
    const Widget box = game::parent(grid);

    b.begin_stop("window");
    if (header) {
      rows_.add_part(b, header);
      b.note_reference(header);
    }
    // the market's sub-windows (Trade Posts, Profit Routes, ...): the window's other boxes; at most one shows
    Widget panel = nullptr;
    for (Widget k : game::shown_children(window))
      if (k != content && !game::is_under(content, k) && !game::texts_under(k).empty()) panel = k;

    // the boxes around the goods, in the window's order: before them the good picked, after them the market
    std::vector<Widget> before, after;
    bool past = false;
    for (Widget k : game::shown_children(box)) {
      if (k == grid) { past = true; continue; }
      if (k == header || game::is_under(header, k)) continue;
      (past ? after : before).push_back(k);
    }
    Widget needs = nullptr;
    if (!before.empty()) {
      b.begin_stop("good");
      for (Widget k : before) {
        // the holdings' needs (the Needs tab): a table of their own, after
        if (const Widget list = game::first_where(k, [](Widget w) { return game::class_name(w) == "CPdxGuiScrollArea"; }))
          if (!needs) needs = list;
        if (needs) b.note_reference(game::parent(needs));
        good_area(b, k);
        if (needs) {   // the list's controls above it (Your Holdings)
          const std::vector<game::Item> items = game::items(game::parent(needs));
          for (std::size_t i = 0; i < items.size(); ++i)
            if (items[i].kind != game::Kind::Text && !game::is_under(items[i].widget, needs))
              rows_.add(b, items[i], rows_.nodes().label(items, i, rows_.frame()));
        }
      }
      if (needs) needs_table(b, needs);
    }
    b.begin_stop("goods");
    goods(b, grid);
    if (!after.empty()) {
      b.begin_stop("market");
      for (Widget k : after) rows_.add_part(b, k);
    }

    const bool open = panel != nullptr;
    if (open) {
      b.begin_stop("panel");
      panel_rows(b, panel);
      if (!was_open_) focus_stop(core::Key("panel"));
    } else if (was_open_) {
      if (back_) focus_row(*back_);
      else focus_stop(core::Key("market"));
    }
    was_open_ = open;
  }

 private:
  // The good picked: up to its tabs, its words in order, its amounts (a word and a number side by side, "Surplus"
  // "+51": one row) and its bare numbers (its price) named by the tooltip of the box around them; then the rest as
  // the window's rows.
  void good_area(core::GraphBuilder& b, Widget area) {
    std::vector<Widget> noted;
    const std::vector<Widget> order =
        game::every_where(area, [](Widget w) { return game::is_text(w) || game::is_button(w); });
    for (Widget t : order) {
      if (game::is_button(t)) break;   // the tabs: the rest is the window's rows
      if (std::find(noted.begin(), noted.end(), t) != noted.end()) continue;
      const std::string text = said(t);
      if (text.empty()) continue;
      if (!core::is_number(text)) {
        // a word: read here unless it names the number after it
        const Widget box = game::parent(t);
        std::vector<Widget> texts;
        for (Widget k : game::shown_children(box))
          if (game::is_text(k) && !said(k).empty()) texts.push_back(k);
        if (texts.size() == 2 && texts[0] == t && core::is_number(said(texts[1]))) {
          rows_.add(b, rows_.item_of(texts[1]), text + loc::current().punctuation().list + said(texts[1]));
          b.note_reference(t);
          noted.push_back(texts[1]);
        } else {
          rows_.add(b, rows_.item_of(t), text);
        }
        continue;
      }
      number(b, t, area);
    }
    rows_.add_part(b, area);
  }

  // A bare number (a price, an amount, a count beside an icon): named by the nearest box around it, within `area`,
  // whose tooltip says something ("Buy Price" over 0.032; "Buying 37 Barrels of Fish" over 37.8): that line, with
  // the number after it unless the line says it; Space reads that box's tooltip.
  void number(core::GraphBuilder& b, Widget t, Widget area) {
    const std::string text = said(t);
    RowExtras extras;
    std::string label;
    for (Widget p = game::parent(t); p && p != area && label.empty(); p = game::parent(p)) {
      const std::string tip = rows_.nodes().tip_line(game::path(rows_.surface().widget, p), p, rows_.frame());
      if (tip.empty()) continue;
      label = tip.find(text) != std::string::npos ? tip : tip + loc::current().punctuation().list + text;
      extras.tooltip_from = p;
      extras.named_from = tip;
    }
    rows_.add(b, rows_.item_of(t), label.empty() ? text : label, extras);
  }

  // A panel over the window (Profit Route Owners, Profit Routes, Trade Posts, ...): its boxes top to bottom, each
  // entry with a person in it (a trader, a route's owner) read whole, the person after what the entry says (the
  // window's rows would read the person's box as the person alone); a sort dropdown with no words of its own is
  // "Sort by".
  void panel_rows(core::GraphBuilder& b, Widget panel) {
    std::vector<Widget> boxes = game::shown_children(panel);   // the panel is a window around one box
    if (boxes.size() == 1 && !game::shown_children(boxes[0]).empty()) boxes = game::shown_children(boxes[0]);
    for (Widget box : boxes) {
      for (Widget portrait : game::portraits_under(box)) {
        Widget own = portrait;
        for (Widget p = game::parent(portrait); p && p != box && game::portraits_under(p).size() <= 1; p = game::parent(p))
          own = p;
        if (own == portrait) continue;
        rows_.add_part(b, own, true);
        b.note_reference(own);
      }
      for (const game::Item& i : game::items(box))
        if (i.kind == game::Kind::Dropdown && game::name(i.widget).rfind("sort", 0) == 0 && i.label.empty())
          rows_.add(b, i, game::speakable(game::localize("sort_by")));
      rows_.add_part(b, box);
    }
  }

  // The holdings' needs of the good (the Needs tab): above the list, its heading ("Holding"), its order ("Sorted by
  // Market Priority"), Your Holdings (read in the good's stop) and an icon over each column of needs, the good's and
  // its category's (named by their tooltips, "Total need for Cattle"); in the list, each holding: its priority, its
  // county's coat of arms, its name (a button that opens it), and a cell per column (a check when met, else what is
  // still needed, "0" for no need); holdings with no need folded into one line ("1 Holding with no Need").
  // A table: each holding a row named by its name and priority, its cells under the icons' words.
  void needs_table(core::GraphBuilder& b, Widget scroll) {
    const Widget section = game::parent(scroll);
    auto under_button = [section](Widget w) {
      for (Widget p = game::parent(w); p && p != section; p = game::parent(p))
        if (game::is_button(p)) return true;
      return false;
    };
    std::string heading, order;
    std::vector<std::string> columns;
    for (Widget w : game::every_where(section, [&](Widget x) {
           if (x == scroll || game::is_under(x, scroll) || under_button(x)) return false;
           return game::is_text(x) || game::class_name(x) == "CPdxGuiIcon";
         })) {
      if (game::is_text(w)) {
        const std::string s = said(w);
        if (s.empty()) continue;
        if (heading.empty()) heading = s;
        else order += (order.empty() ? std::string() : loc::current().punctuation().list) + s;
        continue;
      }
      const std::string tip = rows_.nodes().tip_line(game::path(rows_.surface().widget, w), w, rows_.frame());
      if (!tip.empty()) columns.push_back(tip);
    }
    // the list: the box whose every entry holds words
    const Widget list = game::first_where(scroll, [](Widget w) {
      const std::vector<Widget> kids = game::shown_children(w);
      if (kids.empty()) return false;
      for (Widget k : kids)
        if (game::texts_under(k).empty()) return false;
      return true;
    });
    b.begin_stop("needs");
    core::GraphSheet sheet(b, "tm:needs:");
    sheet.region(order.empty() ? heading : order, columns);
    if (!heading.empty()) {
      std::vector<core::NodeVtablePtr> heads;
      heads.push_back(core::controls::text([heading] { return heading; }));
      for (const std::string& c : columns) heads.push_back(core::controls::text([c] { return c; }));
      sheet.headings(std::move(heads));
    }
    used_.clear();
    if (list)
      for (Widget entry : game::shown_children(list)) holding(sheet, entry, columns.size());
    sheet.finish();
    b.note_reference(scroll);
  }

  // A holding of the needs: its name (the button's words, else the line's longest words) with its priority; the
  // last texts its cells, one per column.
  void holding(core::GraphSheet& sheet, Widget entry, std::size_t columns) {
    const std::vector<Widget> texts = game::texts_under(entry);
    Widget name = nullptr;
    std::string priority;
    for (Widget t : texts) {
      const Widget p = game::parent(t);
      if (p && game::is_button(p) && !said(t).empty()) { name = t; break; }
    }
    if (!name) {
      std::size_t longest = 0;
      for (Widget t : texts)
        if (const std::size_t n = said(t).size(); n > longest) { longest = n; name = t; }
    } else if (!texts.empty() && texts[0] != name) {
      priority = said(texts[0]);
    }
    if (!name) return;
    std::string label = said(name);
    if (!priority.empty()) label += loc::current().punctuation().list + priority;
    std::string key = label;
    for (int n = 2; !used_.insert(key).second; ++n) key = label + '\x1f' + std::to_string(n);
    const void* ref = &*keys_.insert(key).first;
    const Widget press = game::parent(name);
    RowExtras extras;
    extras.tooltip_from = game::is_button(press) ? press : nullptr;
    game::Item item = rows_.item_of(game::is_button(press) ? press : name);
    core::NodeVtablePtr primary = rows_.row(item, label, extras);
    std::vector<std::pair<int, core::NodeVtablePtr>> cells;
    if (texts.size() >= columns)
      for (std::size_t c = 0; c < columns; ++c) {
        const Widget t = texts[texts.size() - columns + c];
        std::string s = said(t);
        if (s.empty()) s = game::speakable(game::localize("TRADE_NEEDS_TOOLTIP_MET"));   // the check
        cells.emplace_back(static_cast<int>(c) + 1, rows_.row(rows_.item_of(t), s));
      }
    sheet.row_at(primary, ref, std::move(cells));
  }

  // The goods: the headings of the two sections (a context each), the two buttons choosing what the numbers are,
  // and each box of goods with its category (a region, named by the category's tooltip and its need) or "Misc.".
  void goods(core::GraphBuilder& b, Widget grid) {
    std::vector<Widget> boxes;   // the boxes of the categories (a category's cell and its goods)
    for (Widget g : game::every_where(grid, is_goods)) boxes.push_back(game::parent(g));
    auto in_box = [&boxes](Widget w) {
      for (Widget x : boxes)
        if (w == x || game::is_under(w, x)) return true;
      return false;
    };
    bool section = false;
    int region = 0;
    const std::vector<Widget> order = game::every_where(grid, [&](Widget w) {
      if (is_goods(w)) return true;
      if (in_box(w)) return false;
      for (Widget p = game::parent(w); p && p != grid; p = game::parent(p))
        if (game::is_button(p)) return false;
      return game::is_button(w) || (game::is_text(w) && !said(w).empty());
    });
    for (Widget w : order) {
      if (game::is_text(w)) {   // a section's heading
        if (section) b.pop_context();
        b.push_context(said(w));
        section = true;
        b.note_reference(w);
        continue;
      }
      if (game::is_button(w)) {   // Show Balance, Show Tradable Amounts
        rows_.add(b, rows_.item_of(w), rows_.nodes().label(rows_.item_of(w), rows_.frame()));
        continue;
      }
      // a category: its cell (the box's other child) is the region's first row, named by its tooltip's first line
      // and its need (Space: its needs and the goods that supply them); "Misc." is a text there
      const Widget cat = game::parent(w);
      b.set_region(core::Key("tm:cat:" + std::to_string(region++)));
      for (Widget k : game::shown_children(cat)) {
        if (k == w) continue;
        const std::string name = category_name(k);
        b.note_reference(k);
        if (name.empty()) continue;
        RowExtras extras;
        extras.tooltip_from = rows_.tooltip_holder(k, 12);
        extras.named_from = extras.tooltip_from ? name.substr(0, name.find(loc::current().punctuation().list)) : std::string();
        rows_.add(b, rows_.item_of(k), name, extras);
        break;
      }
      for (Widget good : game::shown_children(w)) add_good(b, good);
      b.set_region(core::Key(""));
    }
    if (section) b.pop_context();
  }

  // A category's cell: its tooltip's first line (the category's name) and its need when shown; or its text
  // ("Misc.").
  std::string category_name(Widget cell) {
    std::string name;
    if (const Widget holder = rows_.tooltip_holder(cell, 12))
      name = rows_.nodes().tip_line(game::path(rows_.surface().widget, holder), holder, rows_.frame());
    for (Widget t : game::texts_under(cell)) {
      const std::string s = said(t);
      if (s.empty()) continue;
      if (name.empty()) name = s;
      else if (core::is_number(s)) name += loc::current().punctuation().list + s;
    }
    return name;
  }

  // A good: Enter picks it. Named by its tooltip's first line: on the button itself when the market has no balance
  // for it ("Beer"), on its content when it has ("Cattle Surplus: 51").
  void add_good(core::GraphBuilder& b, Widget good) {
    const Widget holder = rows_.tooltip_holder(good, 16);
    std::string label;
    if (holder) label = rows_.nodes().tip_line(game::path(rows_.surface().widget, holder), holder, rows_.frame());
    if (label.empty())
      for (Widget t : game::texts_under(good))
        if (const std::string s = said(t); !s.empty()) { label = s; break; }
    RowExtras extras;
    extras.tooltip_from = holder;
    extras.named_from = label;
    rows_.add(b, rows_.item_of(good), label, extras);
  }

  WindowRows rows_;
  std::unordered_set<std::string> keys_;   // the holdings' names: each row's identity
  std::unordered_set<std::string> used_;   // the names given a row in this render
  bool was_open_ = false;
  std::optional<core::ControlId> back_;   // the row focus was on when the panel opened
};

}  // namespace

void register_trade_market(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<TradeMarketScreen>());
}

}  // namespace ck3::app
