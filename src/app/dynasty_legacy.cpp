// The Dynasty Legacies window (`dynasty_legacy_window` in `middle`, game/gui/window_dynasty_legacy.gui; Open Legacies
// on the House window's Dynasty tab, CDynastyLegacyWindow).
//
// From the picture: the header ("Dál gCais Dynasty Legacies"); the dynasty's coat of arms, its renown and the cost of
// the next legacy over a progress bar, how many legacies it has, a line of explanation; then a list of legacy tracks
// (Servants of God, Heroic Bloodline, Legitimacy...), each its icon, name and motto at the left and its five legacies
// in a row at the right, each a button (unlocked in order; greyed with the reason in its tooltip).
//
// The model: a stop for the dynasty (the tree reader: the coat of arms has no tooltip here, and the progress bar
// says what "Renown: 120, Cost: 250" says), and a stop for the tracks, each a
// region under its name (Ctrl+Up and Ctrl+Down from track to track): its motto, the legacies unlocked (a box with a
// tooltip and nothing else, said "unlocked"), then the rest as the window's rows read them (Enter unlocks the next).
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "game/gui.h"
#include "game/scan.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

class DynastyLegacyScreen : public ModelledScreen {
 public:
  DynastyLegacyScreen()
      : ModelledScreen("dynasty_legacy", "middle", "dynasty_legacy_window"), rows_(*this, "dl:"), reader_(rows_, "dl:") {
    known_by({"CDynastyLegacyWindow"});
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    rows_.begin(surface, current_frame());
    reader_.begin();
    // the tracks: each the smallest box around a name-and-motto box that also holds the track's buttons
    std::vector<Widget> tracks;
    for (Widget box : game::every_where(window, [](Widget w) { return is_name_box(w); })) {
      Widget track = game::parent(box);
      while (track && track != window && !game::first_where(track, [](Widget w) { return game::is_button(w); }))
        track = game::parent(track);
      // (not the renown and cost beside the coat of arms: a track has its legacies, several buttons; not a legacy's
      // own name and "Unlock", on its button)
      if (track && track != window && !game::is_button(track) && game::every_where(track, [](Widget w) {
            return game::is_button(w) && !game::is_portrait_or_coat(w) && !game::texts_under(w).empty();
          }).size() >= 2)
        if (std::find(tracks.begin(), tracks.end(), track) == tracks.end()) tracks.push_back(track);
    }
    if (tracks.empty()) { missing("legacy tracks"); return; }
    const Widget list = game::parent(tracks.front());

    b.begin_stop("dynasty");
    if (const Widget header = part(window, "header")) {
      rows_.add_part(b, header);
      b.note_reference(header);
    }
    b.note_reference(list);
    for (Widget k : game::shown_children(window)) reader_.read(b, k);
    reader_.finish(b);

    b.begin_stop("legacies");
    for (Widget track : tracks) {
      std::vector<Widget> words;
      if (const Widget box = game::first_where(track, [](Widget w) { return is_name_box(w); }))
        for (Widget t : game::shown_children(box))
          if (game::is_text(t)) words.push_back(t);
      const std::string name = words.empty() ? std::string() : said(words.front());
      b.set_region(core::Key("dl:track:" + game::path(rows_.surface().widget, track)));
      if (!name.empty()) b.push_context(name);
      if (!words.empty()) b.note_reference(words.front());
      if (words.size() > 1) {   // the motto
        rows_.add(b, rows_.item_of(words[1]), said(words[1]));
        b.note_reference(words[1]);
      }
      unlocked(b, track);
      rows_.add_part(b, track);   // the legacies still to unlock
      if (!name.empty()) b.pop_context();
    }
    b.set_region(core::Key());
  }

 private:
  // The legacies unlocked (they come first: a track unlocks in order): no button and no words, only a box whose
  // tooltip is the legacy; said "unlocked", as the lifestyle's perks are.
  void unlocked(core::GraphBuilder& b, Widget track) {
    for (Widget box : game::every_where(track, [](Widget w) {
           return game::class_name(w) == "CPdxGuiVBoxLayout" && game::shown_children(w).empty();
         })) {
      const Widget slot = game::parent(game::parent(box));
      if (!slot || game::first_where(slot, [](Widget w) { return game::is_button(w); })) continue;
      const std::string name = rows_.nodes().tip_line(game::path(rows_.surface().widget, box), box, rows_.frame());
      if (name.empty()) continue;
      RowExtras extras;
      extras.tooltip_from = box;
      extras.named_from = name;
      extras.description = loc::text("perk.unlocked");
      rows_.add(b, rows_.item_of(box), name, extras);
    }
  }

  // A track's name and motto: a box of exactly two texts and no button.
  static bool is_name_box(Widget w) {
    if (game::is_text(w) || game::first_where(w, [](Widget x) { return game::is_button(x); })) return false;
    int texts = 0;
    for (Widget k : game::shown_children(w)) texts += game::is_text(k) ? 1 : 0;
    return texts == 2 && game::texts_under(w).size() == 2;
  }

  WindowRows rows_;
  TreeReader reader_;
};

}  // namespace

void register_dynasty_legacy(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<DynastyLegacyScreen>());
}

}  // namespace ck3::app
