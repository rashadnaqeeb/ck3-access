// The Encyclopedia (`jomini_encyclopedia` in the `top` layer; game/gui/jomini/encyclopedia/jomini_encyclopedia.gui).
// Opened from the main menu and from the in-game menu.
//
// From the picture: a title; down the left a column of pages (All Pages, Accolade Attributes, Advice, Buildings ...
// Tutorial Lessons), the one being shown lit; across the top of the right side a search field, a Search button,
// and three small picture buttons (clear the search, back and forward through earlier searches); under them the
// page: a long scrolling list of entries, each a heading with a small picture beside it and a paragraph or more of
// text under it, many of its words linked.
//
// Three stops. The pages are tabs, starting on the lit one. The search field and its buttons are the second: Enter
// on the field types into it, and Enter again searches, as it does for the mouse. The page is the third, and where
// focus starts: one row per entry, named by its heading, so typing a few letters reaches any of the 1,200 game
// concepts; its text is read after the heading, and Space opens the text as a page whose linked words can be
// followed. The game builds every entry of the page as widgets (a `dynamicgridbox`, unlike Game Rules' grid), so the
// list is read from the screen.
#include <memory>
#include <unordered_map>

#include "app/screens.h"
#include "app/speech.h"
#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

constexpr const char* kLayer = "top";
constexpr const char* kSurface = "jomini_encyclopedia";

// An entry's two texts, in the .gui file's order: the heading, then the body.
struct Entry { Widget title = nullptr, body = nullptr; };
void texts_of(Widget w, Entry& out, int depth = 0) {
  if (depth > 6 || out.body || game::hidden(w)) return;
  if (game::is_text(w)) { (out.title ? out.body : out.title) = w; return; }
  for (Widget k : game::children(w)) texts_of(k, out, depth + 1);
}

class EncyclopediaScreen : public core::Screen {
 public:
  std::string_view key() const override { return "encyclopedia"; }
  bool is_active() override {
    const game::Surface s = showing(kLayer, kSurface);
    if (!s.widget) return false;
    order_ = 1000 + s.order;
    return true;
  }
  int layer() const override { return order_; }
  bool wrap() const override { return true; }
  std::string screen_name() const override {
    const game::Surface s = showing(kLayer, kSurface);
    const Widget title = game::is_widget(s.widget) ? game::find(s.widget, "header_text") : nullptr;
    return title ? game::label_of(title) : std::string();
  }
  core::Key initial_focus_stop() const override { return core::Key("entries"); }
  // Escape is the window's own shortcut for closing: the game answers it.
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [] { game::keys::pass_to_game(game::keys::Escape); }}};
  }

  // A search (the field's Enter, the Search button, Clear Search, the two history arrows) changes the list while
  // focus is somewhere else, and the screen shows the difference at a glance: say how many entries there are now.
  // The game's search is loose ("zzz" keeps 20 of the 21 governments and only reorders them), so a new first
  // entry counts as a change too. Only once the list has stood for a few frames, and never for a change of page,
  // whose tab says it.
  void on_update() override {
    const std::string now = std::to_string(count_) + ":" + first_;
    if (page_ != said_page_ || said_.empty()) { said_page_ = page_; said_ = now; steady_ = 0; return; }
    if (now == said_) { steady_ = 0; return; }
    if (++steady_ < 4) return;
    said_ = now;
    steady_ = 0;
    speech::speak(loc::text("search.results", {{"count", std::to_string(count_)}}), false);
  }

  void build(core::GraphBuilder& b) override {
    surface_ = showing(kLayer, kSurface);
    const Widget window = surface_.widget;
    if (!game::is_widget(window)) return;
    const Widget main = game::find(window, "main");
    const Widget current = main ? game::find(main, "current") : nullptr;
    if (!current) return;

    // ---- the pages: every button of `main` that is not in the page itself ----
    std::string page;
    b.begin_stop("pages").push_context(loc::text("label.tabs"), loc::text("role.list"));
    int index = 0;
    for (Widget column : game::shown_children(main)) {
      if (column == current) continue;
      for (const game::Item& item : game::items(column)) {
        if (item.kind != game::Kind::Button || item.label.empty()) continue;
        const Widget tab = item.widget;
        const std::string label = item.label;
        const core::ControlId id = core::ControlId::referenced(tab, core::Key("encyclopedia:page:" + std::to_string(index++)));
        b.add_item(id, controls::tab(
                           [label] { return label; },
                           [tab] { return game::is_widget(tab) && game::is_button(tab) && game::pressed_in(tab).value_or(false); },
                           [tab] { if (game::is_widget(tab) && game::is_button(tab) && !game::disabled(tab)) game::click(tab); },
                           false));   // the game marks the tab a frame after the click
        if (item.selected.value_or(false)) { b.set_start(id); page = label; }
      }
    }
    b.pop_context();

    // ---- the search ----
    if (const Widget search = game::find(current, "search_controls")) {
      b.begin_stop("search");
      const std::string base = game::path(window, search);
      std::vector<game::Item> items = game::items(search);
      for (std::size_t i = 0; i < items.size(); i++) {
        game::Item& item = items[i];
        item.key = base + item.key;
        std::string label = nodes_.label(item, current_frame());
        // The field has no caption of its own: the button after it says what it is for.
        if (label.empty() && item.kind == game::Kind::Edit && i + 1 < items.size()) label = items[i + 1].label;
        b.add_item(ItemNodes::id(item, "encyclopedia:"), nodes_.node(surface_, item, label));
      }
    }

    // ---- the page ----
    const Widget list = game::first_where(current, [](Widget w) { return game::is_scroll_area(w); });
    const Widget grid = list ? game::find(list, "entries") : nullptr;
    page_ = page;
    count_ = 0;
    first_.clear();
    if (!grid) return;
    b.begin_stop("entries").push_context(page, loc::text("role.list"));
    core::Screen* screen = this;
    std::unordered_map<std::string, int> seen;
    for (Widget entry : game::children(grid)) {
      if (game::hidden(entry)) continue;
      Entry e;
      texts_of(entry, e);
      if (!e.title) continue;
      const std::string heading = game::speakable(game::raw_text(e.title));
      if (heading.empty()) continue;
      const Widget body = e.body;
      auto read_body = [body] { return game::is_widget(body) && game::is_text(body) ? game::raw_text(body) : std::string(); };
      auto vt = controls::text([heading] { return heading; }, [screen, read_body, body] {
        ItemNodes::open_text(*screen, read_body(), body);
      });
      vt->search_text = [heading] { return heading; };
      vt->announcements.push_back(controls::tooltip_part([read_body] { return game::speakable(read_body()); }));
      // A page is in alphabetical order with a few entries the game puts first: the heading is the identity,
      // counted, because two entries can share one ("Complete Control" is there twice).
      const int nth = seen[heading]++;
      b.add_item(core::ControlId::referenced(entry, core::Key("encyclopedia:entry:" + page + ":" + heading +
                                                              (nth ? "#" + std::to_string(nth) : ""))), vt);
      if (count_++ == 0) first_ = heading;
    }
    b.pop_context();
  }

 private:
  ItemNodes nodes_{*this};
  game::Surface surface_;
  int order_ = 0;
  // The page, its number of entries and the first of them as the last build saw them, and as last spoken for.
  std::string page_, first_, said_page_, said_;
  int count_ = 0, steady_ = 0;
};

}  // namespace

void register_encyclopedia(core::ScreenManager& screens) {
  claim(kLayer, kSurface);
  screens.register_screen(std::make_unique<EncyclopediaScreen>());
}

}  // namespace ck3::app
