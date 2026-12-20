#pragma once
// Turns the rows the scan reads (game/scan.h) into graph nodes, the same way for every screen built from them: a
// button clicks through the game's own handler, a check box is a toggle, a slider steps with Left and Right, a
// dropdown opens its options as a list, a text is a text line. All of them open the widget's tooltip in the tooltip
// reader on Space, and a control with no text of its own is named from its tooltip. A row's tooltip is also read
// after the row itself when focus lands on it (the user, 2026-11-18); Space is for reading it line by line and for
// following the words in it that have a tooltip of their own.
#include <string>
#include <unordered_map>
#include <vector>
#include "core/game_text.h"
#include "core/graph_types.h"
#include "core/overlay_screens.h"
#include "core/screen.h"
#include "game/scan.h"

namespace ck3::app {

// What a modelled screen knows about a row that the scan cannot: the pieces of one control the game lays out as
// separate widgets.
struct RowExtras {
  game::Widget tooltip_from = nullptr;   // whose tooltip Space opens; null = the row's own widget
  game::Widget value_text = nullptr;     // the text widget that shows the control's value (a slider's "50%")
  std::string description;               // read after the row, before its tooltip ("requires a restart")
  std::string named_from;                // a tooltip line the label was built from: not read again after the row
};

// THE GAME NAMES SOME CONTROLS WITH A TEXT BESIDE THEM, not on them: a caption before a text field, a dropdown or a
// slider ("Server ID:" and then the field), the words after a check box. One rule for every screen: such a text is
// the control's name and not a row of its own.
namespace captions {
// The caption of the control at `i` of a run of rows: for a field, a dropdown or a slider with no text of its own,
// the text right before it; for such a check box, the text right after it. Without its closing colon. Empty when
// the control has a text of its own or no text beside it.
std::string of(const std::vector<game::Item>& items, std::size_t i);
// Whether the text at `i` is the caption of the control beside it.
bool is_caption(const std::vector<game::Item>& items, std::size_t i);
// "Server ID:" -> "Server ID" (the full-width colon too).
std::string without_colon(std::string s);
}  // namespace captions

class ItemNodes {
 public:
  explicit ItemNodes(core::Screen& screen) : screen_(screen) {}
  core::Screen& screen() { return screen_; }
  // The row's label: its own text, else the first line of its tooltip, else empty (a picture with nothing to say).
  std::string label(const game::Item& item, int frame);
  // The label of row `i` of a run: its own text, else its caption (see captions above), else the first line of its
  // tooltip.
  std::string label(const std::vector<game::Item>& items, std::size_t i, int frame);
  // The first line of a widget's tooltip. Asking for a tooltip calls into the engine, so the answer is kept under
  // `key` for two seconds, not asked on every render.
  std::string tip_line(const std::string& key, game::Widget w, int frame);
  // Drops every tooltip line kept: the rows were rebuilt under the same paths (an alert dismissed, the next one moved
  // into its place), so what was kept for a path may be another row's.
  void forget_tips() { tip_labels_.clear(); }
  // The tooltip kept under `key` is asked again once the game has drawn a frame (a button the screen pressed itself,
  // whose tooltip says its state).
  void refresh_after_press(const std::string& key);
  // Whether that is still to come (the game has not drawn the frame yet): what is kept for `key` is the old state.
  bool refreshing(const std::string& key) const {
    const auto r = refresh_after_.find(key);
    return r != refresh_after_.end() && !game::frame_passed_since(r->second);
  }
  // Every line of it, kept the same way.
  const std::vector<std::string>& tip_lines(const std::string& key, game::Widget w, int frame);
  // The same lines with what each carries (its links: a personality line is `TOOLTIP:AI_PERSONALITY_TOOLTIP`).
  const std::vector<core::TextLine>& tip_text_lines(const std::string& key, game::Widget w, int frame);
  // The node for a row of `surface`. What the node SAYS is read from the game when it is said (a state changes
  // under focus, and the game only shows a click's effect a frame later), through the widget pointer, which is
  // checked before every use: a render is at most a few frames old, and is rebuilt before any key acts on it.
  // What it DOES after a list or a tooltip has been open finds the widget again by the row's key.
  core::NodeVtablePtr node(const game::Surface& surface, const game::Item& item, const std::string& label,
                           const RowExtras& extras = {});
  // The identity of a row: the widget, then its path under `prefix`.
  static core::ControlId id(const game::Item& item, const std::string& prefix) {
    return core::ControlId::referenced(item.widget, core::Key(prefix + item.key));
  }
  // Space on a row: `tip_from`'s tooltip in the tooltip reader over `screen`, together with the linked words in the
  // texts at and under `row` itself (null = none). One thing to open opens at once; several are offered as a list;
  // nothing says so.
  static void open_tooltip(core::Screen& screen, game::Widget tip_from, game::Widget row = nullptr);
  // Space on a row whose description is a text of the game's and not a widget's tooltip: `raw` (formatted source,
  // one row per line) in the tooltip reader, its linked words followable. `near` is any widget of the window, for
  // the game's link handler to act for.
  // The page Space opens for a tooltip's formatted text, for a caller that adds to it before opening it.
  static std::shared_ptr<core::TooltipDoc> text_doc(const std::string& raw, game::Widget near);
  static void open_text(core::Screen& screen, const std::string& raw, game::Widget near);
  // A link (for the tooltip reader's chooser) that opens `tip_from`'s tooltip under the name `label`; the widget is
  // checked when the link is followed.
  static core::TooltipLink tooltip_link(std::string label, game::Widget tip_from);
  // A row's tooltip as one spoken run, for reading after the row: its lines joined, without any line that only
  // repeats `label` (or `also`, when given). CALLS THE ENGINE (game::tooltip).
  static std::string tooltip_summary(game::Widget tip_from, const std::string& label, const std::string& also = {});

 private:
  // `frame`: when it was asked; `used`: when it was last read; `widget`: whose answer it is (compared, never read through)
  struct TipLabel { std::vector<std::string> lines; std::vector<core::TextLine> full; int frame; int generation; int used; const void* widget; };
  core::Screen& screen_;
  std::unordered_map<std::string, TipLabel> tip_labels_;
  std::unordered_map<std::string, int> refresh_after_;   // a pressed button's tooltip, asked again after this frame
};

}  // namespace ck3::app
