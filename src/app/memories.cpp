// A character's memories (`memories_window` in the `top` layer; game/gui/window_memories.gui), opened by the
// character window's Memories button.
//
// From the picture (2026-11-20, the player's own): the title "Your Memories" with copy, pin and close; the character's
// portrait in an illustration beside a short text ("These are your significant memories..."), a sort-order button
// under it; then a sheet of paper listing the memories, each a small icon of its kind, a sentence with the people in
// it as links ("I fell in love with Bébinn Briain."), and its date on the right.
//
// Two Tab-stops: the memories, where focus starts, each one row, its sentence then its date, Space for the people
// in it; then the rest: the text, the character, the sort order, copy, pin, close.
#include <algorithm>
#include <memory>

#include "app/app.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/speech.h"
#include "core/graph_builder.h"
#include "game/memories.h"

namespace ck3::app {
namespace {

using game::Widget;

constexpr const char* kLayer = "top";
constexpr const char* kSurface = "memories_window";

void texts_under(Widget w, std::vector<Widget>& out, int depth = 0) {
  if (depth > 20 || game::hidden(w)) return;
  if (game::is_text(w)) { out.push_back(w); return; }
  for (Widget k : game::children(w)) texts_under(k, out, depth + 1);
}

class MemoriesScreen : public ModelledScreen {
 public:
  MemoriesScreen() : ModelledScreen("memories", kLayer, kSurface) {}
  core::Key initial_focus_stop() const override { return core::Key("memories"); }
  std::string screen_name() const override {
    const game::Surface s = surface_now();
    const Widget t = s.widget ? game::find(s.widget, "header_text") : nullptr;
    return t && game::is_text(t) ? game::speakable(game::raw_text(t)) : std::string();
  }

  void on_pop() override {
    ModelledScreen::on_pop();
    shown_.clear();
    land_ = false;
  }

  // Another character's memories in the same window (a name in a memory followed, the window not pinned): their
  // title is said, and focus goes to their first memory.
  void on_update() override {
    const std::string title = screen_name();
    if (title.empty()) return;
    if (!shown_.empty() && title != shown_) {
      speech::speak(title, true);
      land_ = true;   // the next model lands on the first memory
    }
    shown_ = title;
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    surface_ = surface;
    frame_ = current_frame();
    const Widget window = surface.widget;
    const Widget paper = need(window, "paper_contract");
    if (!paper) return;

    // The memories: each entry of the list a row, "sentence, date"; the empty list's own sentence when there are none.
    b.begin_stop("memories");
    for (Widget entry : entries(paper)) {
      std::vector<Widget> texts;
      texts_under(entry, texts);
      Widget sentence = nullptr;
      std::string date;
      for (Widget t : texts) {
        const std::string s = game::speakable(game::raw_text(t));
        if (s.empty()) continue;
        if (!sentence) sentence = t;
        else if (date.empty()) date = s;
      }
      if (!sentence) continue;
      game::Item item = game::describe(sentence, game::path(window, sentence));
      RowExtras extras;
      extras.description = date;
      // Whose memory it is is part of its identity: another character's first memory sits where the last one's did.
      const std::string prefix = "mem:" + screen_name() + "/";
      add(b, item, game::speakable(game::raw_text(sentence)), extras, prefix);
      if (land_) {
        focus_row(ItemNodes::id(item, prefix));   // a pending request: applied to this render
        land_ = false;
      }
    }

    // The rest, in the picture's order: the text, the character, the sort order; then the title's copy, pin, close.
    b.begin_stop("about");
    if (const Widget info = game::find(window, "memory_info_text")) add_text(b, info);
    const Widget header = game::find(window, "header");
    std::vector<game::Item> last;
    for (const game::Item& it : game::items(window)) {
      if (game::is_under(it.widget, paper) || game::name(it.widget) == "memory_info_text") continue;
      if (game::name(it.widget) == "header_text") continue;   // the screen's name
      game::Item item = it;
      item.key = game::path(window, it.widget);
      if (header && game::is_under(it.widget, header)) { last.push_back(item); continue; }
      if (it.button && game::name(it.widget) == "sort_order") add_sort(b, item);
      else if (it.button && game::class_name(it.widget) == "CGuiPortraitButton") add_portrait(b, item);
      else if (it.button) add(b, item, nodes_.label(item, frame_));
      else if (game::is_text(it.widget)) add_text(b, it.widget);   // "this character is dead", when they are
    }
    // Close is first in the title's widgets and last in the picture.
    std::stable_partition(last.begin(), last.end(), [](const game::Item& i) { return game::name(i.widget) != "button_close"; });
    for (const game::Item& item : last)
      if (item.button) add(b, item, nodes_.label(item, frame_));
  }

 private:
  // The list's entries: each memory is a box with its sentence and its date as texts of its own (and its icon in a box
  // beside them); the outermost such boxes under the paper, in order.
  static void entries_under(Widget w, std::vector<Widget>& out, int depth = 0) {
    if (depth > 20 || game::hidden(w)) return;
    for (Widget k : game::shown_children(w))
      if (game::is_text(k)) { out.push_back(w); return; }
    for (Widget k : game::shown_children(w)) entries_under(k, out, depth + 1);
  }
  static std::vector<Widget> entries(Widget paper) {
    std::vector<Widget> out;
    for (Widget k : game::shown_children(paper)) entries_under(k, out);
    return out;
  }

  void add(core::GraphBuilder& b, const game::Item& item, const std::string& label, const RowExtras& extras = {},
           const std::string& prefix = "mem:") {
    if (!label.empty()) b.add_item(ItemNodes::id(item, prefix), nodes_.node(surface_, item, label, extras));
  }
  // The sort order says which way the list runs, and says it again when pressed (the user, 2026-11-20): the game shows
  // it only as the icon's frame (`MemoriesWindow.IsListOrderDescending`), read from the window itself. "Newest" and
  // "Oldest" are the game's own words for a date sort (the ledger's).
  void add_sort(core::GraphBuilder& b, const game::Item& item) {
    const std::string label = nodes_.label(item, frame_);
    if (label.empty()) return;
    core::NodeVtablePtr vt = nodes_.node(surface_, item, label);
    core::NodeAnnouncement order([] {
      const std::optional<bool> newest = game::memories::newest_first();
      if (!newest) return std::string();
      return game::speakable(game::localize(*newest ? "creation_date_least" : "creation_date_most"));
    }, true);
    order.urgent = true;
    vt->announcements.insert(vt->announcements.begin() + 1, order);
    b.add_item(ItemNodes::id(item, "mem:"), vt);
  }

  // The character: a portrait whose tooltip may start with their opinion of you ("-11"): named by the first other
  // line, the opinion read after it.
  void add_portrait(core::GraphBuilder& b, const game::Item& item) {
    std::string name, opinion;
    for (const std::string& line : nodes_.tip_lines(item.key, item.widget, frame_)) {
      const bool is_opinion = line.size() > 1 && (line[0] == '+' || line[0] == '-') &&
                              line.find_first_not_of("0123456789", 1) == std::string::npos;
      if (is_opinion && opinion.empty() && name.empty()) opinion = line;
      else if (name.empty()) name = line;
    }
    if (name.empty()) return;
    RowExtras extras;
    extras.description = opinion;
    extras.named_from = opinion;   // the name line is the label; the opinion line is said already
    add(b, item, name, extras);
  }

  void add_text(core::GraphBuilder& b, Widget t) {
    game::Item item = game::describe(t, game::path(surface_.widget, t));
    add(b, item, game::speakable(game::raw_text(t)));
  }

  ItemNodes nodes_{*this};
  std::string shown_;   // the title last seen: whose memories these are
  bool land_ = false;   // they changed: focus goes to the first memory
  game::Surface surface_;
  int frame_ = 0;
};

}  // namespace

void register_memories(core::ScreenManager& screens) { screens.register_screen(std::make_unique<MemoriesScreen>()); }

}  // namespace ck3::app
