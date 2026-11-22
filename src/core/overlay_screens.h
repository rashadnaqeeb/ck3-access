#pragma once
// The two mod-owned child screens every window can open: the option list behind a dropdown, and the tooltip
// reader. Ported from wotr-access src/Screens/ChoiceSubmenuScreen.cs, src/Screens/TooltipScreen.cs and
// src/UI/Tooltips/TooltipFlowBuilder.cs. Both are only ever CHILD screens (is_active is false): opening pushes one
// onto the screen it was opened from, Back pops it, and focus returns to where it was because each screen keeps its
// own graph state.
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "core/screen.h"

namespace ck3::core {

// ---- the option list ----
class ChoiceScreen : public Screen {
 public:
  // Opens the list over `from` (its deepest child). `current` is the selected option or -1. `on_select` gets the
  // picked index; the list then closes. `tooltip`, if set, owns Space on option i. `descriptions`, if given, holds
  // what option i does, read after the option like any control's tooltip (a game rule's settings each explain
  // themselves; not in wotr-access, whose option lists were bare names).
  static void open(Screen& from, std::string title, std::vector<std::string> options, int current,
                   std::function<void(int)> on_select, std::function<void(int)> tooltip = {},
                   std::vector<std::string> descriptions = {});

  ChoiceScreen(std::string title, std::vector<std::string> options, int current, std::function<void(int)> on_select,
               std::function<void(int)> tooltip, std::vector<std::string> descriptions = {});
  std::string_view key() const override { return "overlay.choice"; }
  bool is_active() override { return false; }
  std::string screen_name() const override { return title_; }
  bool wrap() const override { return true; }
  std::vector<ScreenAction> actions() override;
  void build(GraphBuilder& b) override;

 private:
  void close();
  std::string title_;
  std::vector<std::string> options_, descriptions_;
  int current_;
  std::function<void(int)> on_select_, tooltip_;
};

// ---- the tooltip reader ----
// A tooltip as a DOCUMENT: a flat list of rows (a heading is a row with a level, not a section). The game layer
// builds one from the game's tooltip, with the markup already removed and every word that has a tooltip of its own
// turned into a link on its row. Built at the moment Space is pressed, never cached on a control.
struct TooltipDoc;
struct TooltipLink {
  std::string label;                                 // what the chooser calls it: the linked word
  std::function<std::shared_ptr<TooltipDoc>()> open;  // resolved when followed; null result = nothing there
};
struct TooltipRow {
  std::string text;
  int heading_level = 0;           // 1 to 6 for a heading row: read as "<text>, heading level N"
  std::vector<TooltipLink> links;  // what Space on this row can follow
  bool header = false;             // the name line: a document with nothing else says so
  // What Enter on the row does: a click on the words the game makes clickable in it ("Holder: Earl X" opens his
  // window); given the page, for a chooser of several. Null: Enter does nothing.
  std::function<void(Screen&)> activate;
};
struct TooltipDoc {
  std::vector<TooltipRow> rows;
};

class TooltipScreen : public Screen {
 public:
  // Opens a document page over `from` (its deepest child): Space on a control, or a link followed from a page.
  static void open(Screen& from, TooltipDoc doc);
  // Opens a chooser page: one button per drill target.
  static void open_menu(Screen& from, std::string title, std::vector<TooltipLink> links);
  // The drill-in dispatch: nothing to follow speaks "no tooltip"; exactly one target opens it; more open the
  // chooser, with the control's own tooltip first as "View tooltip".
  static void follow(Screen& from, std::shared_ptr<TooltipDoc> own, std::vector<TooltipLink> links);

  explicit TooltipScreen(TooltipDoc doc);
  // A chooser entry's page, summarized in one run (its rows joined), for reading after the entry's name.
  std::string summary(std::size_t i);
  TooltipScreen(std::string title, std::vector<TooltipLink> links);
  std::string_view key() const override { return "overlay.tooltip"; }
  bool is_active() override { return false; }
  // No screen name: opening goes straight to the content.
  std::vector<ScreenAction> actions() override;
  void build(GraphBuilder& b) override;

 private:
  bool is_doc_;
  TooltipDoc doc_;
  std::string title_;
  std::vector<TooltipLink> links_;
  std::vector<std::optional<std::string>> summaries_;   // each entry's page in one run, asked when first spoken
};

}  // namespace ck3::core
