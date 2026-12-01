// A character's memories (memories.h).
//
// From the picture (2026-11-20, the player's own): the title "Your Memories" with copy, pin and close; the character's
// portrait in an illustration beside a short text ("These are your significant memories..."), a sort-order button
// under it; then a sheet of paper listing the memories, each a small icon of its kind, a sentence with the people in
// it as links ("I fell in love with Bébinn Briain."), and its date on the right.
//
// One Tab-stop (the user, 2026-11-20): the text, the character, the sort order; the memories, a region whose context
// is the title, each "sentence, date" (Enter opens the person in it, Space their tooltip); copy, pin, close.
#include "core/game_text.h"
#include "app/memories.h"

#include <algorithm>
#include <memory>

#include "app/app.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/speech.h"
#include "game/memories.h"

namespace ck3::app {
namespace {

using game::Widget;

constexpr const char* kLayer = "top";
constexpr const char* kSurface = "memories_window";

// The list's entries: each memory is a box with its sentence and its date as texts of its own (and its icon in a box
// beside them); the outermost such boxes under the paper, in order.
void entries_under(Widget w, std::vector<Widget>& out, int depth = 0) {
  if (depth > 20 || game::hidden(w)) return;
  for (Widget k : game::shown_children(w))
    if (game::is_text(k)) { out.push_back(w); return; }
  for (Widget k : game::shown_children(w)) entries_under(k, out, depth + 1);
}
std::vector<Widget> entries(Widget paper) {
  std::vector<Widget> out;
  for (Widget k : game::shown_children(paper)) entries_under(k, out);
  return out;
}

}  // namespace

game::Surface MemoriesPart::surface() {
  game::Surface s = showing(kLayer, kSurface);
  if (s.widget && (!game::is_widget(s.widget) || game::hidden(s.widget))) s.widget = nullptr;
  return s;
}

std::string MemoriesPart::title(const game::Surface& s) {
  const Widget t = s.widget ? game::find(s.widget, "header_text") : nullptr;   // lint: any (a name only)
  return t && game::is_text(t) ? game::speakable(game::raw_text(t)) : std::string();
}

bool MemoriesPart::build(core::GraphBuilder& b, const game::Surface& s, const std::string& stop, Parts& parts,
                         bool start_on_first) {
  surface_ = s;
  frame_ = current_frame();
  close_row_.reset();
  const Widget window = s.widget;
  // essential: without it the memories cannot be told from the rest of the window, and a window that gives up is read
  // whole by the fallback (the memories window is not one of those the character window's sweep reads)
  const Widget paper = parts.essential(window, "paper_contract");
  if (!paper) return false;
  const std::string name = title(s);

  b.begin_stop(stop);
  b.set_region(core::Key());
  b.push_level("top");   // counted among themselves: "1 of 3", as the bottom
  // The top: the text, the character, the sort order (and "this character is dead", when they are). The title's own
  // buttons wait for the bottom.
  if (const Widget info = parts.find(window, "memory_info_text")) add_text(b, info);
  const Widget header = parts.find(window, "header");
  std::vector<game::Item> last;
  for (const game::Item& it : game::items(window)) {
    if (game::is_under(it.widget, paper) || game::name(it.widget) == "memory_info_text") continue;
    if (game::name(it.widget) == "header_text") continue;   // the region's name
    game::Item item = it;
    item.key = game::path(window, it.widget);
    if (header && game::is_under(it.widget, header)) { last.push_back(item); continue; }
    if (it.button && game::name(it.widget) == "sort_order") add_sort(b, item);
    else if (it.button && game::is_portrait(it.widget)) add_portrait(b, item);
    else if (it.button) add(b, item, nodes_.label(item, frame_));
    else if (game::is_text(it.widget)) add_text(b, it.widget);
  }
  b.pop_context();

  // The memories: a region named by the title; each "sentence, date"; the empty list's own sentence when none.
  b.set_region(core::Key("mem:list"));
  b.push_context(name);
  // Whose memory it is is part of its identity: another character's first memory sits where the last one's did.
  const std::string prefix = "mem:" + name + "/";
  bool first_memory = true;
  for (Widget entry : entries(paper)) {
    std::vector<Widget> texts = game::texts_under(entry);
    Widget sentence = nullptr;
    std::string date;
    for (Widget t : texts) {
      const std::string str = game::speakable(game::raw_text(t));
      if (str.empty()) continue;
      if (!sentence) sentence = t;
      else if (date.empty()) date = str;
    }
    if (!sentence) continue;
    game::Item item = game::describe(sentence, game::path(window, sentence));
    RowExtras extras;
    extras.description = date;
    add(b, item, game::speakable(game::raw_text(sentence)), extras, prefix);
    if (start_on_first && first_memory) {
      b.set_start(ItemNodes::id(item, prefix));   // where focus starts when the screen opens
      first_memory = false;
    }
    if (land_) {   // a pending request: applied to this render
      if (land_quietly_) place_focus(ItemNodes::id(item, prefix));
      else focus_row(ItemNodes::id(item, prefix));
      land_ = false;
    }
  }
  b.pop_context();

  // The bottom: copy, pin, close (Close is first in the title's widgets and last in the picture).
  b.set_region(core::Key());
  b.push_level("bottom");
  std::stable_partition(last.begin(), last.end(), [](const game::Item& i) { return game::name(i.widget) != "button_close"; });
  for (const game::Item& item : last) {
    if (!item.button) continue;
    add(b, item, nodes_.label(item, frame_));
    if (game::name(item.widget) == "button_close") close_row_ = ItemNodes::id(item, "mem:");
  }
  b.pop_context();
  land_ = false;   // a list with nothing in it has no first memory
  return true;
}

void MemoriesPart::add(core::GraphBuilder& b, const game::Item& item, const std::string& label, const RowExtras& extras,
                       const std::string& prefix) {
  if (!label.empty()) b.add_item(ItemNodes::id(item, prefix), nodes_.node(surface_, item, label, extras));
}

// The sort order says which way the list runs, and says it again when pressed (the user, 2026-11-20): the game shows
// it only as the icon's frame (`MemoriesWindow.IsListOrderDescending`), read from the window itself. "Newest" and
// "Oldest" are the game's own words for a date sort (the ledger's).
void MemoriesPart::add_sort(core::GraphBuilder& b, const game::Item& item) {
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

// The character: a portrait whose tooltip may start with their opinion of you ("-11"): named by the first other line,
// the opinion read after it.
void MemoriesPart::add_portrait(core::GraphBuilder& b, const game::Item& item) {
  std::string name, opinion;
  for (const std::string& line : nodes_.tip_lines(item.key, item.widget, frame_)) {
    if (core::is_opinion(line) && opinion.empty() && name.empty()) opinion = line;
    else if (name.empty()) name = line;
  }
  if (name.empty()) return;
  RowExtras extras;
  extras.description = opinion;
  extras.named_from = opinion;   // the name line is the label; the opinion line is said already
  add(b, item, name, extras);
}

void MemoriesPart::add_text(core::GraphBuilder& b, Widget t) {
  game::Item item = game::describe(t, game::path(surface_.widget, t));
  add(b, item, game::speakable(game::raw_text(t)));
}

namespace {

// The memories window left open without the character window (closed under it): a screen of its own, the one stop.
class MemoriesScreen : public ModelledScreen {
 public:
  MemoriesScreen() : ModelledScreen("memories", kLayer, kSurface) { known_by({"CMemoriesWindow"}); }
  core::Key initial_focus_stop() const override { return core::Key("memories"); }
  std::string screen_name() const override { return MemoriesPart::title(surface_now()); }
  void on_pop() override {
    ModelledScreen::on_pop();
    shown_.clear();
  }

  // Another character's memories in the same window (a name in a memory followed, the window not pinned): their
  // title is said, and focus goes to their first memory.
  void on_update() override {
    const std::string t = screen_name();
    if (t.empty()) return;
    if (!shown_.empty() && t != shown_) {
      speech::speak(t, true);
      part_.land_on_first();
    }
    shown_ = t;
  }

 protected:
  // While the character window is open, and read by its own model, the memories are its stop, not a screen. (Read
  // live, as the character window's own screen does: it goes the moment the window is hidden, and so the memories are
  // taken up then, not after the window beneath has been heard.) A character window that gave up leaves them here,
  // to this model or, failing it, the fallback.
  bool ready(const game::Surface&) override {
    return !window_shown("CCharacterWindow", "middle", "character_window") || given_up_now("character_window");
  }
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    if (!need(surface.widget, "paper_contract")) return;
    part_.build(b, surface, "memories", parts(), true);
  }

 private:
  MemoriesPart part_{*this};
  std::string shown_;   // the title last seen: whose memories these are
};

}  // namespace

void register_memories(core::ScreenManager& screens) { screens.register_screen(std::make_unique<MemoriesScreen>()); }

}  // namespace ck3::app
