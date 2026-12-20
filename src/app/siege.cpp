// A siege's window (`siege_window` in `middle`, game/gui/window_siege.gui; a siege on the map, or the army window's
// siege, CSiegeWindow).
//
// From the picture: a title bar of the fort's state (an icon whose tooltip is the progress), "Siege of Tralee", the
// winter, buttons to select the besieging armies and the holding, Go to location and Close; the progress bar between
// the besieger's and the defender's coats of arms with the time left; the fort's level and the loot; the soldiers on
// each side (an army button per besieging army, the garrison's number); then the daily progress, the siege weapons,
// the next siege event and what it was, and Assault Fort.
//
// The model: one stop, the title first, then the window down its tree (app/tree_reader.h) as the regiment and army
// windows are read, with two readings of its own: the soldiers named by the lines of their box's tooltip ("Besieging
// Army: 627", "Garrison: 184"; an army's button that counts more than the line, by the line's words), and a box of a few words with a tooltip of its own one row ("Daily Siege Progress,
// 1.1 /day", "Siege Event, 20 days").
#include <memory>
#include <string>
#include <vector>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/tree_reader.h"
#include "app/window_rows.h"
#include "core/game_text.h"
#include "core/graph_builder.h"
#include "core/message_builder.h"
#include "game/gui.h"
#include "game/scan.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

class SiegeScreen : public ModelledScreen {
 public:
  SiegeScreen() : ModelledScreen("siege", "middle", "siege_window"), rows_(*this, "sg:"), reader_(rows_, "sg:") {
    known_by({"CSiegeWindow"});
    reader_.read_own = [this](core::GraphBuilder& b, Widget box) { return soldiers(b, box) || words(b, box); };
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget progress = essential(window, "progressbar_area");
    if (!progress) return;
    rows_.begin(surface, current_frame());
    reader_.begin();
    defender_ = part(window, "defender_side");
    attackers_ = part(window, "allied_unit_icon_item");
    b.begin_stop("siege");
    if (const Widget title = part(window, "title")) {   // first: what the window is
      rows_.add(b, rows_.item_of(title), said(title));
      b.note_reference(title);
    }
    reader_.read(b, window);
    reader_.finish(b);
    rows_.add_part(b, window);   // what the reading did not take
  }

 private:
  std::string tip_line(Widget w) { return rows_.nodes().tip_line(game::path(rows_.surface().widget, w), w, rows_.frame()); }

  // The box of both sides' soldiers (its tooltip "Number of Soldiers", "Besieging Army: 627", "Garrison: 184"): each
  // besieging army's button and the garrison's number, each named by the tooltip's line with its number in it.
  bool soldiers(core::GraphBuilder& b, Widget box) {
    if (!defender_ || !attackers_ || !game::is_under(defender_, box) || !game::is_under(attackers_, box)) return false;
    const std::vector<std::string>& lines =
        rows_.nodes().tip_lines(game::path(rows_.surface().widget, box), box, rows_.frame());
    if (lines.empty()) return false;   // a box around the soldiers' own box
    auto named = [&lines](const std::string& number) {
      for (const std::string& line : lines)
        if (core::has_number(line, number)) return line;
      return number;
    };
    const std::string garrison = said(defender_);
    const std::string garrison_line = named(garrison);
    for (Widget army : game::all_where(attackers_, [](Widget w) { return game::is_button(w); })) {
      const std::vector<Widget> texts = game::texts_under(army);
      if (texts.empty()) continue;
      const std::string number = said(texts.front());
      std::string name = named(number);
      // the button counts what the tooltip does not (870 on the button, "Besieging Army: 655"): named by the words
      // of the tooltip's first other count (the garrison's is the second), the button's own number after them
      if (name == number) {
        for (const std::string& line : lines) {
          const std::size_t colon = line.find(": ");
          if (line == garrison_line || colon == std::string::npos || !core::is_number(line.substr(colon + 2))) continue;
          name = line.substr(0, colon) + ": " + number;
          break;
        }
      }
      rows_.add(b, rows_.item_of(army), name);
      b.note_reference(army);
    }
    RowExtras extras;
    extras.tooltip_from = box;
    extras.named_from = garrison_line;
    rows_.add(b, rows_.item_of(defender_), extras.named_from, extras);
    b.note_reference(box);
    rows_.add_part(b, box);   // anything else in it
    return true;
  }

  // A box of two or three texts and nothing to press, with a tooltip of its own: one row of its words, Space the
  // tooltip ("Daily Siege Progress, 1.1 /day"; "Siege Event, 20 days").
  bool words(core::GraphBuilder& b, Widget box) {
    if (game::is_text(box) || game::is_button(box)) return false;
    if (game::first_where(box, [](Widget w) { return game::is_button(w); })) return false;
    const std::vector<Widget> texts = game::texts_under(box);
    if (texts.size() < 2 || texts.size() > 3 || tip_line(box).empty()) return false;
    core::MessageBuilder m;
    for (Widget t : texts)
      if (const std::string s = said(t); !s.empty()) m.list_item().fragment(s);
    RowExtras extras;
    extras.tooltip_from = box;
    rows_.add(b, rows_.item_of(texts.front()), m.build(), extras);
    b.note_reference(box);
    return true;
  }

  WindowRows rows_;
  TreeReader reader_;
  Widget defender_ = nullptr;
  Widget attackers_ = nullptr;
};

}  // namespace

void register_siege(core::ScreenManager& screens) { screens.register_screen(std::make_unique<SiegeScreen>()); }

}  // namespace ck3::app
