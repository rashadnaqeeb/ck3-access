// Ctrl+M, Messages: the game's message feed (the column of messages at the bottom right, kept 120 game days), from
// anywhere in a game. One row per message, newest first: its title, its description, its date. Enter opens what the
// message is about: the one character or title it shows, or a list of them when there are several (its portraits
// and coats of arms, the game's own buttons); with none, Enter folds the message open or shut as a click does.
// Delete or Backspace dismisses it (the game's right-click), and Dismiss all ends the list (the game's
// Ctrl+Shift+F). docs/game-facts.md, "The message feed".
#include "app/hud_rows.h"
#include "app/mod_screen.h"
#include "app/screens.h"
#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/loc.h"
#include "core/message_builder.h"
#include "core/overlay_screens.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;
namespace keys = game::keys;


// The feed's entries: the shown children of `message_feed` that have a header. Children with something in them and
// none with a header: the header is gone (a patch renamed it), not the messages. (An empty feed has one child, an
// empty `expander`.)
std::vector<Widget> entries(Widget feed_surface, Parts& parts) {
  std::vector<Widget> out;
  const Widget list = parts.find(feed_surface, "message_feed");
  if (!list) return out;
  bool filled = false;
  for (Widget e : game::shown_children(list)) {
    filled = filled || !game::children(e).empty();
    if (Parts::optional(e, "header")) out.push_back(e);   // a test: which children are messages
  }
  if (filled && out.empty()) parts.missing("header");
  return out;
}

// What a message is about: the shown portrait and coat-of-arms buttons in its text area.
std::vector<Widget> links_of(Widget entry) {
  std::vector<Widget> out;
  // Built only for an entry the game has folded open (Enter folds it first): absent is no fault.
  const Widget area = Parts::optional(entry, "message_feed_text_area");
  if (!area) return out;
  std::function<void(Widget, int)> walk = [&](Widget w, int depth) {
    if (depth > 30 || game::hidden(w)) return;
    if (game::is_button(w) && w != area) {
      if (game::is_portrait_or_coat(w)) {
        out.push_back(w);
        return;
      }
    }
    for (Widget k : game::children(w)) walk(k, depth + 1);
  };
  walk(area, 0);
  return out;
}

class MessagesScreen : public ModScreen {
 public:
  MessagesScreen() : ModScreen("mod.messages") {}
  std::string screen_name() const override { return loc::text("screen.messages"); }

  void model(core::GraphBuilder& b) override {
    const game::Surface feed = hud_rows::part("bottom", "message_feed_widget", parts());
    b.begin_stop("messages");
    std::vector<Widget> list = game::is_widget(feed.widget) ? entries(feed.widget, parts()) : std::vector<Widget>{};
    if (list.size() != last_count_) nodes_.forget_tips();
    last_count_ = list.size();
    if (list.empty()) {
      b.add_label(core::ControlId::structural(core::Key("messages/none")), [] { return loc::text("messages.none"); });
      return;
    }
    // The feed stacks the newest at the bottom, nearest the date: newest first here.
    for (auto it = list.rbegin(); it != list.rend(); ++it) add_entry(b, feed, *it);
    b.add_item(core::ControlId::structural(core::Key("messages/dismiss_all")),
               controls::button([] { return loc::text("alerts.dismiss_all"); },
                                [] { keys::give_shortcut(keys::A + 5, 3); }));   // dismiss_all_notifications, Ctrl+Shift+F
  }

 private:
  void add_entry(core::GraphBuilder& b, const game::Surface& feed, Widget entry) {
    const Widget header = parts().find(entry, "header");
    if (!header) return;
    const std::string title = parts().text_any(header, "title");
    core::MessageBuilder label;
    label.list_item().fragment(title);
    label.list_item().fragment(parts().text_any(entry, "text"));
    label.list_item().fragment(parts().text_any(header, "date"));
    game::Item item = game::describe(header, game::path(feed.widget, header));
    // The header's own tooltip only says how to click; the message's is on its icon.
    RowExtras extras;
    if (const Widget icon = parts().find(header, "message_type")) extras.tooltip_from = icon;
    core::NodeVtablePtr vt = nodes_.node(feed, item, label.build(), extras);
    MessagesScreen* screen = this;
    // Space: the message's tooltip together with the links in its description. A message the game merged others
    // into says "You, Ulf and 2 others ...", and the names behind "2 others" are that link's tooltip.
    {
      const Widget tip_from = extras.tooltip_from ? extras.tooltip_from : header;
      const std::string key = item.key;
      vt->on_tooltip = [screen, tip_from, key] {
        const game::Surface f = hud_rows::part("bottom", "message_feed_widget");
        const Widget h = game::is_widget(f.widget) ? game::resolve(f.widget, key) : nullptr;
        if (!h || !game::is_widget(tip_from)) return;
        ItemNodes::open_tooltip(*screen, tip_from, game::parent(h));
      };
    }
    auto fold = vt->on_activate;
    // Found again when pressed by the header's path: the entry's widgets of this render may be gone by then.
    const std::string key = item.key;
    vt->on_activate = [screen, key, fold] {
      const game::Surface f = hud_rows::part("bottom", "message_feed_widget");
      const Widget h = game::is_widget(f.widget) ? game::resolve(f.widget, key) : nullptr;
      const Widget e = h ? game::parent(h) : nullptr;
      std::vector<Widget> links = e ? links_of(e) : std::vector<Widget>{};
      if (links.empty()) { if (fold) fold(); return; }
      // Following a link opens one of the game's windows: the player goes there, out of this screen.
      if (links.size() == 1) { game::click(links[0]); screen->close(); return; }
      std::vector<std::string> names, paths;
      for (Widget l : links) {
        // A portrait's tooltip begins with the character's opinion of you ("+100") and names them after it.
        const core::GameText tip = core::clean_game_text(game::tooltip(l));
        std::string name;
        for (const core::TextLine& line : tip.lines)
          if (line.text.find_first_not_of("+-0123456789. ") != std::string::npos) { name = line.text; break; }
        names.push_back(name.empty() ? loc::text("fallback.unlabelled") : name);
        paths.push_back(game::path(f.widget, l));
      }
      core::ChoiceScreen::open(*screen, loc::text("messages.links"), names, -1, [screen, paths](int i) {
        const game::Surface f2 = hud_rows::part("bottom", "message_feed_widget");
        const Widget w = game::is_widget(f2.widget) ? game::resolve(f2.widget, paths[i]) : nullptr;
        if (w && game::is_button(w)) { game::click(w); screen->close(); }
      });
    };
    // The game reuses an entry's widgets for the next message when one goes: the title is part of the identity, so
    // a dismissed message's place is a new row and is read out.
    b.add_item(ItemNodes::id(item, "messages/" + title + "/"), vt);
  }

  ItemNodes nodes_{*this};
  std::size_t last_count_ = 0;
};

}  // namespace

void register_messages(core::ScreenManager& screens) {
  auto s = std::make_unique<MessagesScreen>();
  mod_screens::add(s.get());
  screens.register_screen(std::move(s));
}

}  // namespace ck3::app
