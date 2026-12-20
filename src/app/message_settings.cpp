// Message Settings (`window_message_settings` in `middle`, game/gui/window_message_settings.gui; Ctrl+Shift+M,
// CMessageSettingsWindow).
//
// From the picture: the header (Custom Message, Close, on the log a button that makes the list compact), the tabs
// Settings and Message Log. Settings: a row of column headings ("Filter Group", a search field, "Appearance",
// "Pause"), then the kinds of message in groups ("Character (10)", each folding with its button; the game opens
// every group when it builds it), each kind a line: its name, a dropdown of how it is shown (Toast, Feed, Pop-up,
// Never) and a check box that pauses the game when one comes; under them Reset to Defaults and Apply. Message Log:
// the last 75 messages, newest first, each its title, date, a button to its kind's settings, Discard, then its
// words and whom it is about.
//
// The model: a stop for the header and the tabs; on Settings, a stop for the search field, a TABLE of the kinds
// (core/graph_sheet.h: each group a region named by its button's words; each kind a row whose first cell is its
// dropdown, named by the kind, and the next the pause check box, named by its column), then the footer; on the
// log, each message a region: its row (title, words, date; Space its tooltip), whom it is about, its two buttons.
#include <algorithm>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "app/item_nodes.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "core/graph_sheet.h"
#include "core/game_text.h"
#include "core/loc.h"
#include "core/message_builder.h"
#include "game/gui.h"
#include "game/scan.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

// A grid's built entries in the order it lays them out (row by row).
std::vector<Widget> grid_entries(Widget grid) {
  std::vector<game::GridItem> items = game::grid_items(grid);
  std::sort(items.begin(), items.end(), [](const game::GridItem& a, const game::GridItem& b) {
    return a.row != b.row ? a.row < b.row : a.column < b.column;
  });
  std::vector<Widget> out;
  for (const game::GridItem& i : items)
    if (i.widget && !game::hidden(i.widget)) out.push_back(i.widget);
  return out;
}

class MessageSettingsScreen : public ModelledScreen {
 public:
  MessageSettingsScreen() : ModelledScreen("message_settings", "middle", "window_message_settings"), rows_(*this, "ms:") {
    known_by({"CMessageSettingsWindow"});
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    rows_.begin(surface, current_frame());
    b.begin_stop("window");
    if (const Widget header = part(window, "header")) {
      rows_.add_part(b, header);
      b.note_reference(header);
    }
    if (const Widget tabs = part(window, "message_settings_tabs")) rows_.add_part(b, tabs);

    const Widget scroll = essential(window, "message_group_scrollarea");   // null on the log
    if (scroll) {
      settings(b, window, scroll);
      return;
    }
    log(b, window);
  }

 private:
  void settings(core::GraphBuilder& b, Widget window, Widget scroll) {
    // the column headings, with the search field among them: the field named by the heading before it, the
    // heading after the dropdowns' names the pause check boxes'
    std::string pause;
    const Widget box = game::parent(scroll);
    const std::vector<Widget> kids = game::shown_children(box);
    if (!kids.empty() && kids.front() != scroll) {
      const Widget heads = kids.front();
      b.begin_stop("filter");
      std::vector<game::Item> items = game::items(heads);
      for (std::size_t i = 0; i < items.size(); ++i) {
        if (items[i].kind == game::Kind::Text) { pause = items[i].label; continue; }
        std::string label = captions::of(items, i);
        if (label.empty()) label = loc::text("label.search");
        rows_.add(b, rows_.item_of(items[i].widget), label);
      }
      b.note_reference(heads);
    }

    b.begin_stop("messages");
    used_.clear();
    core::GraphSheet sheet(b, "ms:list:");
    // the groups, or, while the search field holds something, the kinds that match it
    if (const Widget groups = part(window, "message_groups_container"); groups && !game::hidden(groups)) {
      for (Widget group : game::shown_children(groups)) {
        const Widget fold = game::first_where(group, [](Widget w) { return game::is_button(w); });
        const Widget grid = Parts::optional(group, "filters_in_group");   // a group the game has folded has none shown
        const game::Item fold_item = fold ? rows_.item_of(fold) : game::Item{};
        if (!grid || game::hidden(grid)) {
          // folded: the button, to open it
          sheet.region("");
          if (fold) sheet.line(rows_.row(fold_item, fold_item.label));
          continue;
        }
        if (fold) b.note_reference(fold);
        game::build_whole(grid);   // at most a few dozen kinds a group
        sheet.region(fold_item.label, {std::string()});
        for (Widget entry : grid_entries(grid)) kind(b, sheet, entry, fold_item.label, pause);
      }
    }
    if (const Widget found = part(window, "serach_text_filter_container"); found && !game::hidden(found)) {
      sheet.region("", {std::string()});
      for (Widget entry : game::shown_children(found)) kind(b, sheet, entry, std::string(), pause);
    }
    sheet.finish();

    b.begin_stop("footer");
    if (const Widget footer = part(window, "footer")) rows_.add_part(b, footer);
  }

  // A kind of message: its dropdown named by it (Space its tooltip, what the kind is), then its pause check box.
  void kind(core::GraphBuilder& b, core::GraphSheet& sheet, Widget entry, const std::string& group, const std::string& pause) {
    const std::vector<game::Item> items = game::items(entry);
    const game::Item* name = nullptr;
    const game::Item* choice = nullptr;
    const game::Item* toggle = nullptr;
    for (const game::Item& i : items) {
      if (i.kind == game::Kind::Text && !name) name = &i;
      else if (i.kind == game::Kind::Dropdown && !choice) choice = &i;
      else if (i.kind == game::Kind::Toggle && !toggle) toggle = &i;
    }
    if (!name || !choice) { rows_.add_part(b, entry); return; }   // not a kind's shape: read as it is
    // the row's identity: its group's and its kind's names (a kind may be in two groups), kept for as long as the
    // screen
    std::string key = group + '\x1f' + name->label;
    for (int n = 2; !used_.insert(key).second; ++n) key = group + '\x1f' + name->label + '\x1f' + std::to_string(n);
    const void* ref = &*names_.insert(key).first;
    RowExtras extras;
    extras.tooltip_from = name->widget;
    core::NodeVtablePtr primary = rows_.row(rows_.item_of(choice->widget), name->label, extras);
    core::NodeVtablePtr pausing = toggle ? rows_.row(rows_.item_of(toggle->widget), pause.empty() ? toggle->label : pause) : nullptr;
    sheet.row_at(primary, ref, {{1, pausing}});
    b.note_reference(entry);
  }

  void log(core::GraphBuilder& b, Widget window) {
    b.begin_stop("log");
    // the log's two grids (whole and compact) have no names: the one shown
    for (Widget grid : game::all_where(window, [](Widget w) { return game::is_grid(w); })) {
      game::build_whole(grid);   // at most 75 messages (MESSAGE_HISTORY_LOG_MAX_MESSAGES)
      for (Widget entry : grid_entries(grid)) message(b, entry);
    }
    b.set_region(core::Key());
    rows_.add_part(b, window);   // what else the log shows
  }

  // A message: a region; its row (title, words, date), then whom it is about and its buttons.
  void message(core::GraphBuilder& b, Widget entry) {
    const std::vector<Widget> texts = game::texts_under(entry);
    if (texts.size() < 2) { rows_.add_part(b, entry); return; }
    b.set_region(core::Key("ms:log:" + game::path(rows_.surface().widget, entry)));
    const Widget title = texts[0];
    const Widget date = texts[1];
    // its words: the next text that is not an opinion's number (absent in the compact list)
    Widget words = nullptr;
    if (texts.size() > 2) {
      const std::string s = said(texts[2]);
      if (!core::is_number(s) && !core::is_opinion(s)) words = texts[2];
    }
    core::MessageBuilder m;
    m.list_item().fragment(said(title));
    if (words) m.list_item().fragment(said(words));
    m.list_item().fragment(said(date));
    RowExtras extras;
    extras.tooltip_from = title;
    rows_.add(b, rows_.item_of(title), m.build(), extras);
    b.note_reference(title);
    b.note_reference(date);
    if (words) b.note_reference(words);
    rows_.add_part(b, entry);
  }

  WindowRows rows_;
  std::unordered_set<std::string> names_;   // the kinds' names: each row's identity
  std::unordered_set<std::string> used_;    // the names given a row in this render
};

}  // namespace

void register_message_settings(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<MessageSettingsScreen>());
}

}  // namespace ck3::app
