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
#include "app/modelled_screen.h"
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
void texts_of(Widget w, Entry& out) {
  const std::vector<Widget> texts = game::all_where(w, [](Widget x) { return game::is_text(x); }, 6);
  if (!texts.empty()) out.title = texts[0];
  if (texts.size() > 1) out.body = texts[1];
}

class EncyclopediaScreen : public ModelledScreen {
 public:
  EncyclopediaScreen() : ModelledScreen("encyclopedia", kLayer, kSurface) { known_by({"encyclopedia"}); }
  core::Key initial_focus_stop() const override { return core::Key("entries"); }

  // A search (the field's Enter, the Search button, Clear Search, the two history arrows) changes the list while
  // focus is somewhere else, and the screen shows the difference at a glance: say how many entries there are now.
  // The game's search is loose ("zzz" keeps 20 of the 21 governments and only reorders them), so a new first
  // entry counts as a change too. Only once the game has drawn the new list through a whole frame unchanged (it
  // fills the list as it goes), and never for a change of page, whose tab says it.
  void on_update() override {
    const std::string now = std::to_string(count_) + ":" + first_;
    if (page_ != said_page_ || said_.empty()) { said_page_ = page_; said_ = seen_ = now; return; }
    if (now == said_) { seen_ = now; return; }
    if (now != seen_) { seen_ = now; seen_at_ = game::frame_counter(); seen_render_ = renders_; return; }
    if (renders_ == seen_render_ || !game::frame_passed_since(seen_at_)) return;   // read again, a game frame later
    said_ = now;
    speech::speak(loc::text("search.results", {{"count", std::to_string(count_)}}), false);
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    surface_ = surface;
    renders_++;
    const Widget window = surface.widget;
    const Widget main = need(window, "main");
    const Widget current = main ? need(main, "current") : nullptr;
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
    if (const Widget search = part(current, "search_controls")) {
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
    const Widget grid = list ? game::find(list, "entries") : nullptr;   // lint: any (lacking below)
    page_ = page;
    count_ = 0;
    first_.clear();
    if (!grid) return lacking("the list `entries`", game::find_any(current, "entries") != nullptr);   // lint: any (the report itself: lacking)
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
  // The page, its number of entries and the first of them as the last build saw them, and as last spoken for.
  std::string page_, first_, said_page_, said_, seen_;
  int count_ = 0, seen_at_ = -1, renders_ = 0, seen_render_ = 0;
};

}  // namespace

void register_encyclopedia(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<EncyclopediaScreen>());
}

}  // namespace ck3::app
