#pragma once
// The rows of one of the game's in-game windows, made the same way in every window built from its widgets: a
// widget named by its tooltip (an icon, a coat of arms), a person (a portrait), a resource (an icon and a number).
// The character window was the first; any window with portraits, coats of arms or resources makes its rows here.
//
// A WindowRows belongs to one screen. begin() is called at the top of each render with the window and the frame;
// the rows' keys are paths under the window, after the screen's prefix ("cw:").
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "app/item_nodes.h"
#include "app/modelled_screen.h"
#include "core/graph_builder.h"
#include "game/scan.h"

namespace ck3::core { class MessageBuilder; }

namespace ck3::app {

// A character's five skills as the game prints them (a `skills_grid` of bare numbers, in the game's order of skills:
// diplomacy, martial, stewardship, intrigue, learning), each named by its game concept: "Diplomacy 14", one list
// item each.
void skill_fragments(core::MessageBuilder& m, game::Widget skills);

class WindowRows {
 public:
  WindowRows(core::Screen& screen, std::string prefix) : nodes_(screen), prefix_(std::move(prefix)) {}

  void begin(const game::Surface& surface, int frame) {
    surface_ = surface;
    frame_ = frame;
    presses_.clear();
    names_.clear();
    selected_.clear();
  }
  const game::Surface& surface() const { return surface_; }
  int frame() const { return frame_; }
  ItemNodes& nodes() { return nodes_; }
  const std::string& prefix() const { return prefix_; }

  // A widget of the window as a row of the scan, its key its path under the window.
  game::Item item_of(game::Widget w) const { return game::describe(w, game::path(surface_.widget, w)); }
  // The row's identity among the screen's rows.
  core::ControlId id(const game::Item& item) const { return ItemNodes::id(item, prefix_); }
  core::NodeVtablePtr row(const game::Item& item, const std::string& label, const RowExtras& extras = {});
  // Enter on the row of `row_widget`, however it is read (add_part too), clicks `instead`: a button whose tooltip
  // and words are on it but whose click the game put on a button covering it (a county's district: the tooltip on
  // the slot, `GUIDistrictItem.OnClick` on its `district_button`). For this render (begin() forgets it).
  void press_instead(game::Widget row_widget, game::Widget instead) { presses_.push_back({row_widget, instead}); }
  // The row of `row_widget`, however it is read (add_part too), says `label` in place of what it shows: a picture
  // with no words whose name the game has only in its data (a kind of district to construct; evaluated()). For this
  // render.
  void name_instead(game::Widget row_widget, std::string label) { names_.push_back({row_widget, std::move(label)}); }
  // The row of `row_widget` says "selected" while `expression`, a .gui condition evaluated in its data contexts,
  // is true: a choice the game marks only by a picture beside it (an activity's kind, by a glow whose `visible`
  // is that condition). Asked when the row is spoken (CALLS THE ENGINE, game/text.h). For this render.
  void selected_when(game::Widget row_widget, std::string expression) {
    selected_.push_back({row_widget, std::move(expression)});
  }
  // A .gui expression evaluated in the data contexts of `w` (a widget found this render), as a text of that widget
  // would show it, spoken form ("[DistrictType.GetName]": "Assay District"). Kept about two seconds per widget and
  // expression, asked again sooner when the widget at that place is another. CALLS THE ENGINE (game/text.h).
  std::string evaluated(game::Widget w, const std::string& expression);
  // The row, when it has a label.
  void add(core::GraphBuilder& b, const game::Item& item, const std::string& label, const RowExtras& extras = {});
  // The first widget at or under `w`, breadth first, whose tooltip says something (at most `limit` looked at);
  // null when none does.
  game::Widget tooltip_holder(game::Widget w, std::size_t limit);
  // A widget whose words are its tooltip's first line (an icon, a coat of arms): the widget itself, or the first
  // widget inside it that has a tooltip (a modifier's tooltip is on its icon, inside the grid's entry).
  // What it said.
  std::string add_tip(core::GraphBuilder& b, game::Widget w);
  // A person: "name, age", how they relate to you, `caption` ("Liege") when the relation does not say it, their
  // opinion (printed in the largest box around the portrait, inside `around`, that holds no other portrait; or in
  // `opinion_elsewhere`; `around` the portrait itself: nothing around it), their own opinion of a liege or host, and how they died. Enter opens their character,
  // Backspace their interactions, Space their tooltip.
  // Whether it was added: a portrait whose tooltip names no one (an empty slot) is not.
  // `press`: what Enter clicks in place of the portrait (an entry of a list to pick from: its own button picks them).
  bool add_person(core::GraphBuilder& b, game::Widget portrait, game::Widget around, const std::string& caption = {},
                  game::Widget opinion_elsewhere = nullptr, game::Widget press = nullptr);
  // The same person's node, not added (a model that makes it a group's header: a family tree's person over their
  // children); null when the portrait names no one. Its id: id(item_of(portrait)).
  core::NodeVtablePtr person(core::GraphBuilder& b, game::Widget portrait, game::Widget around,
                             const std::string& caption = {}, game::Widget opinion_elsewhere = nullptr,
                             game::Widget press = nullptr);
  // A resource (gold, prestige, piety, soldiers...): named by its icon's game concept (`icon_gold`: "Gold"), else
  // by its tooltip's first line up to a colon; the numbers after. The tooltip sits on the box around the icon and
  // the number.
  void add_resource(core::GraphBuilder& b, game::Widget entry);
  // A PART OF THE WINDOW READ AS THE FALLBACK READS IT, for a model that knows where a part is and what it is for
  // but not every row in it (the part varies with what the window is for; a mod may add to it): every row in the
  // game's order, a text that names the control beside it as its caption (item_nodes.h), a portrait as a person
  // (add_person) with the words in its own box as its caption ("Sender", "Guardian"), a coat of arms by its tooltip. A row the model read already in this render (a node refers to it or
  // to a box around it, below `part`, or it was noted) is not read again. `people_last`: the part's people after
  // its other rows (a block of effects beside the portrait of whom they are on).
  void add_part(core::GraphBuilder& b, game::Widget part, bool people_last = false);
  // The same for a part made of lists under headings ("Planned Great Projects" over its projects): a text alone in
  // its box's row, with a list after it in the same box, is the heading of what follows it up to the next one: a
  // context and a region (`Ctrl+Up`/`Ctrl+Down`), not a row.
  void add_headed_part(core::GraphBuilder& b, game::Widget part);
  // A PART IN SECTIONS UNDER HEADINGS, at any depth (a holy site's "Effects" and "Holy Site for Faiths (4)", a
  // contract's "Feudal Taxes" over its levels): a heading is a short text that is not a sentence nor a "name: value"
  // line, alone (or alone in a box with nothing to press), with words in a later sibling; it is a context and a region
  // (`Ctrl+Up`/`Ctrl+Down`) over the siblings after it, to the next heading. A box holding a heading further down is
  // read the same way; the rest as add_part reads it. `read`: the model's own reading of a child, before anything else
  // (true: it read it); `holds`: a box to go into because something in it is the model's own.
  struct Sections {
    std::function<bool(core::GraphBuilder&, game::Widget)> read;
    std::function<bool(game::Widget)> holds;
  };
  void add_sectioned_part(core::GraphBuilder& b, game::Widget part, const Sections& hooks = {});
  // The text that makes `w` a heading (see add_sectioned_part) when words follow it among `siblings`; else null.
  static game::Widget heading_of(game::Widget w, const std::vector<game::Widget>& siblings);
  // A CARD OF A LIST HEADED BY A PERSON (a client, a holder of a title): the person, their box the portrait's own
  // (the portrait, their opinion, their coat of arms), with `caption` after how they relate to you; then each coat of
  // arms beside the portrait (their realm, their company); then the rest of the card as add_part reads it. (add_part
  // alone takes the person's box to be the largest around the portrait, the whole card, and reads the card as them.)
  // False, and nothing read, when the portrait shows no one (an empty slot): the caller reads the card.
  bool add_card(core::GraphBuilder& b, game::Widget portrait, game::Widget card, const std::string& caption = {});
  // One portrait of a part, as add_part reads it.
  // `captioned`: the one text of their box names what they are here (not in a block of their effects).
  void add_portrait(core::GraphBuilder& b, game::Widget portrait, game::Widget part, bool captioned = true);
  // One of several choices drawn as a round button with a ring around the chosen one (a court position's tasks, the
  // intrigue window's countermeasures): a radio button named by `label`, chosen while `ring` is shown, Enter clicks
  // `button` (the game decides what a click on the chosen one does), Space opens `tip_from`'s tooltip. `key` names it
  // among the screen's rows.
  void add_choice(core::GraphBuilder& b, game::Widget button, game::Widget ring, game::Widget tip_from,
                  const std::string& label, const std::string& key);
  // A pick of a list whose entry shows itself pressed in while picked but takes no click of its own: the click is
  // `clicked()`'s button, asked when pressed (an entry's covering button, which the game swaps once one is picked).
  // "selected" while the entry is pressed in; Space the tooltip of `tip_from()`.
  void add_pick(core::GraphBuilder& b, game::Widget entry, std::function<game::Widget()> clicked,
                std::function<game::Widget()> tip_from, const std::string& label, const std::string& key);

 private:
  // A bare number (`text` shows `number`) as the tooltip of a small box around it below `stop` names it; empty when
  // none does. `from`: that box.
  std::string named_number(game::Widget text, const std::string& number, game::Widget stop, game::Widget* from);
  ItemNodes nodes_;
  std::vector<game::Widget> captions_said_;   // add_part: the captions read into a person's row in this part
  std::vector<std::pair<game::Widget, game::Widget>> presses_;   // press_instead
  std::vector<std::pair<game::Widget, std::string>> names_;      // name_instead
  std::vector<std::pair<game::Widget, std::string>> selected_;   // selected_when
  struct Evaluated { game::Widget widget; int frame; int generation; std::string text; };
  std::map<std::string, Evaluated> evaluated_;                    // evaluated(), by path and expression
  std::string prefix_;
  game::Surface surface_;
  int frame_ = 0;
};

}  // namespace ck3::app
