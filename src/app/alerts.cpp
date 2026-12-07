// Ctrl+A, Alerts: the game's three kinds of thing waiting for the player, from anywhere in a game. Offers first (the
// diplomatic items: proposals and replies, which time out: the days left are read), then the alerts (the top bar's
// icons: an heir unmarried, advice), then the tips (the Tips panel's list, its groups as tree items). Each is a
// region (Ctrl+Up, Ctrl+Down); the alerts and the tips end in Dismiss all, the offers do not: an offer's right-click
// answers it (CInteractionReplyItem::OnRightClick), so dismissing them all turned them all down (the user,
// 2026-12-07). Enter does the game's click, Delete or Backspace its right-click, which dismisses. docs/design-notes.md, "The in-game hub"; docs/game-facts.md, "Alerts and
// diplomatic items". The Tips panel builds its list only while it is open: the screen opens it, and closes it again
// when it goes if it was closed before.
#include <set>

#include "app/hud_rows.h"
#include "app/mod_screen.h"
#include "app/screens.h"
#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/loc.h"
#include "core/message_builder.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

// The buttons of a dynamicgridbox's entries (each entry a container holding one button), shown ones only.
std::vector<Widget> grid_buttons(Widget top, std::string_view grid) {
  return game::entry_buttons(top ? game::find(top, grid) : nullptr);   // lint: any (on a key; the model finds it)
}

void right_click_all(const std::vector<Widget>& buttons) {
  for (Widget w : buttons)
    if (game::is_widget(w) && !game::disabled(w)) game::right_click(w);
}

class AlertsScreen : public ModScreen {
 public:
  AlertsScreen() : ModScreen("mod.alerts") {}
  // The game sounds Ctrl+A itself (the user, 2026-11-20).
  bool plays_sounds() const override { return false; }
  std::string screen_name() const override { return loc::text("screen.alerts"); }

  void on_push() override {
    // The Tips panel's list exists only while the panel is open.
    const Widget container = tips_container();
    opened_tips_ = false;
    open_.clear();   // the game's groups are as the game has them now
    closing_.clear();
    if (container && game::hidden(container)) {
      if (const Widget button = tips_button()) { game::click(button); opened_tips_ = true; }
    }
  }
  void on_pop() override {
    ModScreen::on_pop();
    const Widget container = tips_container();
    if (opened_tips_ && container && !game::hidden(container))
      if (const Widget button = tips_button()) game::click(button);
    opened_tips_ = false;
  }

  void model(core::GraphBuilder& b) override {
    const game::Surface top = hud_rows::part("hud_layer", "ingame_topbar", parts());
    b.begin_stop("alerts");
    const Widget topw = game::is_widget(top.widget) ? top.widget : nullptr;
    const std::vector<Widget> offers = game::entry_buttons(parts().find(topw, "diplomatic_items")),
                              alerts = game::entry_buttons(parts().find(topw, "alert_items"));
    // What on_push and on_pop press to open and close the Tips panel.
    const game::Surface panel = hud_rows::part("hud_layer", "action_items", parts());
    parts().expect(panel.widget, "suggestions_button");
    parts().expect(panel.widget, "action_items_container");
    // One gone (dismissed, timed out) and the rest move up into its place under the same paths: the tooltip lines
    // kept for the paths are then other rows'.
    const std::size_t count = offers.size() * 1000 + alerts.size() * 100 + tip_entries().size();
    if (count != last_count_) nodes_.forget_tips();
    last_count_ = count;
    // An empty kind is left out (the user, 2026-11-20); with nothing at all, one row says so.
    const std::vector<Widget> tips = game::is_widget(hud_rows::part("hud_layer", "action_items").widget) ? tip_entries()
                                                                                                       : std::vector<Widget>{};
    if (offers.empty() && alerts.empty() && tips.empty()) {
      // The Tips panel opened by on_push shows from the game's next frame: nothing is said until it has.
      const Widget container = tips_container();
      if (opened_tips_ && container && game::hidden(container)) return;
      b.add_label(core::ControlId::structural(core::Key("alerts/none")), [] { return loc::text("alerts.none"); });
      return;
    }
    if (!offers.empty()) region(b, "offers", loc::text("alerts.offers"), top, offers, true);
    if (!alerts.empty()) region(b, "alerts", loc::text("alerts.alerts"), top, alerts, false);
    if (!tips.empty()) this->tips(b);
  }

 private:
  static Widget tips_button() {
    const game::Surface s = hud_rows::part("hud_layer", "action_items");
    return game::is_widget(s.widget) ? game::find(s.widget, "suggestions_button") : nullptr;   // lint: any (model() expects it)
  }
  static Widget tips_container() {
    const game::Surface s = hud_rows::part("hud_layer", "action_items");
    return game::is_widget(s.widget) ? game::find_any(s.widget, "action_items_container") : nullptr;   // lint: any (model() expects it)
  }

  void dismiss_all_row(core::GraphBuilder& b, const std::string& key, std::function<void()> dismiss) {
    b.add_item(core::ControlId::structural(core::Key("alerts/" + key + "/dismiss_all")),
               controls::button([] { return loc::text("alerts.dismiss_all"); }, std::move(dismiss)));
  }

  // One row of an offer or an alert: named by its tooltip's first line, the texts on it (an offer's days left)
  // after.
  void add_button_row(core::GraphBuilder& b, const game::Surface& top, Widget w, bool days) {
    game::Item item = game::describe(w, game::path(top.widget, w));
    const std::string first = nodes_.tip_line(item.key, w, current_frame());
    core::MessageBuilder label;
    label.list_item().fragment(first.empty() ? item.label : first);
    if (days && !item.label.empty() && !first.empty())
      label.list_item().fragment(loc::text("alerts.days_left", {{"days", item.label}}));
    RowExtras extras;
    extras.named_from = first;
    // The game reuses an entry's widgets for the next one when one goes: what it says is part of its identity, so
    // the row that moves into a dismissed one's place is read out.
    const std::string spoken = label.build();
    b.add_item(ItemNodes::id(item, "alerts/" + spoken + "/"), leaving(nodes_.node(top, item, spoken, extras)));
  }

  void region(core::GraphBuilder& b, const std::string& key, const std::string& title, const game::Surface& top,
              const std::vector<Widget>& buttons, bool days) {
    b.set_region(core::Key("alerts/" + key));
    b.push_context(title);
    for (Widget w : buttons) add_button_row(b, top, w, days);
    // Never for the offers: it would answer every one of them.
    if (key == "alerts")
      // Found again when pressed: the buttons of this render may be gone by then.
      dismiss_all_row(b, key, [] {
        const game::Surface t = hud_rows::part("hud_layer", "ingame_topbar");
        if (game::is_widget(t.widget)) right_click_all(grid_buttons(t.widget, "alert_items"));
      });
    b.pop_context();
  }

  // The Tips panel's entries: a single tip is a button; a group ("You could declare Wars, 4") is a button that
  // folds open the list under it in the game, read here as a tree item whose Right and Left are that button.
  std::vector<Widget> tip_entries() {
    std::vector<Widget> out;
    const Widget container = tips_container();
    const Widget list = container && !game::hidden(container) ? parts().find(container, "current_situation") : nullptr;
    if (!list) return out;
    for (Widget entry : game::shown_children(list))
      if (game::first_where(entry, [](Widget w) { return game::is_button(w); })) out.push_back(entry);
    return out;
  }

  void tips(core::GraphBuilder& b) {
    const game::Surface s = hud_rows::part("hud_layer", "action_items");
    b.set_region(core::Key("alerts/tips"));
    b.push_context(loc::text("alerts.tips"));
    const std::vector<Widget> entries = game::is_widget(s.widget) ? tip_entries() : std::vector<Widget>{};
    for (Widget entry : entries) {
      const Widget head = game::first_where(entry, [](Widget w) { return game::is_button(w); });
      // A single tip's button has a dismiss button in it (button_current_situation_item); a group's has its count
      // instead and folds open `expanded_action_items` (button_current_situation_item_multiple).
      // (tests: only a single tip has the one, only a group the other)
      const Widget expanded = Parts::optional(head, "button_dismiss") ? nullptr : game::find_any(entry, "expanded_action_items");   // lint: any (a test: only a group of tips has it)
      game::Item item = game::describe(head, game::path(s.widget, head));
      const std::string label = nodes_.label(item, current_frame());
      if (!expanded) {
        b.add_item(ItemNodes::id(item, "alerts/tips/" + label + "/"), leaving(nodes_.node(s, item, label)));
        continue;
      }
      core::NodeVtablePtr head_node = nodes_.node(s, item, label);
      // The game builds a group's list only once it has folded it open, a frame after the click: the tree's own
      // state says open at once, and a placeholder stands in for the list until the game has made it.
      const std::string key = item.key;
      const bool shown = !game::hidden(expanded);
      // Closed by the player: the game folds it a frame after the click, and until then it is not taken as open.
      if (!shown) closing_.erase(key);
      if (shown && !closing_.count(key)) open_.insert(key);
      auto header = controls::group([label] { return label; });
      header->on_tooltip = head_node->on_tooltip;
      header->on_secondary = head_node->on_secondary;
      auto toggle = head_node->on_activate;
      header->on_expand = [this, key, toggle, shown] { open_.insert(key); if (!shown && toggle) toggle(); };
      header->on_collapse = [this, key, toggle, shown] {
        open_.erase(key);
        if (shown && toggle) { closing_.insert(key); toggle(); }
      };
      const bool open = open_.count(key) != 0;
      b.begin_group(ItemNodes::id(item, "alerts/tips/"), header, open);
      if (open && !shown)
        b.add_label(core::ControlId::structural(core::Key("alerts/tips/" + key + "/wait")),
                    [] { return loc::text("screen.loading"); });
      if (open && shown)
        for (Widget k : game::shown_children(expanded))
          if (Widget button = game::first_where(k, [](Widget w) { return game::is_button(w); })) {
            game::Item sub = game::describe(button, game::path(s.widget, button));
            const std::string sub_label = nodes_.label(sub, current_frame());
            if (!sub_label.empty()) b.add_item(ItemNodes::id(sub, "alerts/tips/"), leaving(nodes_.node(s, sub, sub_label)));
          }
      b.end_group();
    }
    dismiss_all_row(b, "tips", [this] {
      std::vector<Widget> heads;
      for (Widget entry : tip_entries())
        if (Widget h = game::first_where(entry, [](Widget w) { return game::is_button(w); })) heads.push_back(h);
      right_click_all(heads);
    });
    b.pop_context();
  }

  ItemNodes nodes_{*this};
  bool opened_tips_ = false;
  std::size_t last_count_ = 0;
  std::set<std::string> open_;      // the tip groups open in the tree, by their path
  std::set<std::string> closing_;   // closed by the player, still shown until the game's next frame
};

}  // namespace

void register_alerts(core::ScreenManager& screens) {
  auto s = std::make_unique<AlertsScreen>();
  mod_screens::add(s.get());
  screens.register_screen(std::move(s));
}

}  // namespace ck3::app
