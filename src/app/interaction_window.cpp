// The window of a character interaction (`character_interaction_confirmation_window` in the `middle` layer;
// game/gui/interaction_confirmation.gui, its parts in interaction_templates.gui), opened by most interactions of the
// interaction menu (Send Gift, Sway, Fabricate Hook, Educate Child...). Known by its view,
// CInteractionConfirmationWindow.
//
// From the picture (2026-12-20, Send Gift to the player's half-brother): the interaction's name over the window, its
// icon at the left; "Effects on you" beside the player's portrait and realm's coat of arms, the effects as bullets;
// "Effects on Lorcán mac Donnchad Briain" with his portrait at the right; a check mark and "Will Accept"; the Send
// Gift button. Other interactions add, in the same column: the people apart (three or four portraits, "Sender" and
// "Recipient" under them, buttons to change them), a list to pick someone from, a title, artifact or men-at-arms to
// pick, tabs over the effects (On Accept, On Decline), options (check boxes or radio buttons), what a refusal costs,
// and the cost (build/research/interactions.md has the whole file).
//
// The model follows the window's own column, so whatever the interaction shows is read where it is (the user,
// 2026-12-01: a mod's change costs a row, never the window), each part a Tab-stop in the window's order, content first
// and the answer and the confirm last (the sibling mods: wotr-access's vendor, Stellaris's diplomacy):
//  - people, a picker or anything else the column holds: read as the fallback reads it, portraits as people;
//  - the list to pick someone from: a table (character_table.h) under the window's prompt;
//  - effects: the tabs when shown, then each character's effects under "Effects on X" (a context and a region),
//    their portrait after their effects;
//  - options: under the window's heading for them (else "Options"), each a check box or radio button named by its
//    text, its tooltip (why not, what it does) after it;
//  - the answer and what follows it: "Will Accept" with its number ("+15", "65%"), the reasons after it (the answer's
//    own tooltip, the game's breakdown), what a refusal costs, the cost, and the Send button.
// After an option changes the answer, the new answer is said (after the option's own state).
#include <memory>
#include <string>

#include "app/app.h"
#include "app/character_table.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "app/item_nodes.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/loc.h"
#include "core/message_builder.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

constexpr const char* kLayer = "middle";
constexpr const char* kSurface = "character_interaction_confirmation_window";

class InteractionWindowScreen : public ModelledScreen {
 public:
  InteractionWindowScreen() : ModelledScreen("interaction_window", kLayer, kSurface) {
    known_by({"CInteractionConfirmationWindow"});
  }
  // The window's heading: the interaction's name ("Send Gift"); a scheme's says what it is over that ("Sway Lorcán",
  // "Start Scheme").
  std::string screen_name() const override {
    const game::Surface s = surface_now();
    const Widget title = s.widget ? Parts::optional(s.widget, "header_text") : nullptr;   // ModelledScreen's own title
    Widget header = title;
    while (header && game::parent(header) && game::parent(header) != s.widget &&
           !game::find_any(game::parent(header), "acceptance"))   // lint: any (up to the column's part; model() reports it missing)
      header = game::parent(header);
    if (!header) return ModelledScreen::screen_name();
    core::MessageBuilder m;
    for (Widget t : game::texts_under(header))
      if (const std::string said = game::speakable(game::raw_text(t)); !said.empty()) m.list_item().fragment(said);
    const std::string said = m.build();
    return said.empty() ? ModelledScreen::screen_name() : said;
  }
  // Opened with someone to pick: focus starts on the list.
  core::Key initial_focus_stop() const override {
    const game::Surface s = surface_now();
    return s.widget && Parts::optional(s.widget, "character_list") ? core::Key("pick") : core::Key();   // a test
  }
  void on_update() override {
    table_.update();

    // An option changed the answer: the new answer, after the option's own state.
    const std::optional<core::Key> where = focused_stop();
    if (!answer_.empty() && answer_ != said_answer_) {
      if (!said_answer_.empty() && where && *where == core::Key("options") && speak_) speak_(answer_);
      said_answer_ = answer_;
    }
  }
  void on_pop() override {
    ModelledScreen::on_pop();
    answer_.clear();
    said_answer_.clear();
    picking_ = was_picking_ = false;
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    // The window's column: the box that holds the answer, shown or not (it shows only once there is someone to ask).
    const Widget acceptance = game::find_any(window, "acceptance");   // lint: any (missing() below when absent)
    if (!acceptance) { missing("acceptance"); return; }
    const Widget column = game::parent(acceptance);
    answer_.clear();
    picking_ = false;
    after_pick_.clear();
    bool sending = false;
    int index = 0;
    for (Widget part : game::children(column)) {
      const std::string key = "part" + std::to_string(index++);
      // from the answer on, shown or not (a scheme has none), the last stop: the answer, the cost, Send
      if (part == acceptance) {
        sending = true;
        b.begin_stop("send");
        if (after_pick_.empty()) after_pick_ = "send";
        if (!game::hidden(part)) answer_row(b, part);
        continue;
      }
      if (game::hidden(part)) continue;
      if (sending) { rows_.add_part(b, part); continue; }   // what a refusal costs, the cost, Send
      // the header: the window's title and Close (ModelledScreen), and the interaction's icon
      if (Parts::optional(part, "header_text")) { b.note_reference(part); continue; }   // a test: which part is the header
      const std::string name = game::name(part);
      if (name == "effects") { effects(b, part); if (after_pick_.empty()) after_pick_ = "effects"; continue; }
      if (name == "options_grid" || Parts::optional(part, "options_grid")) {   // a test
        options(b, part);
        if (after_pick_.empty()) after_pick_ = "options";
        continue;
      }
      b.begin_stop(core::Key(key));
      // Someone to pick (interaction_templates.gui's `vbox_interaction_character_list`, `character_list`: the prompt,
      // the list's controls, the list): the people first, then the list as a stop of its own, where focus lands while
      // there is someone to pick. A list the game builds in part is a table (character_table.h).
      const Widget pick = name == "character_list" ? part : Parts::optional(part, "character_list");   // a test
      if (pick) {
        b.note_reference(pick);
        rows_.add_part(b, part);
        b.begin_stop(core::Key("pick"));
        if (const std::vector<CharacterTable::Found> lists = CharacterTable::find(pick); !lists.empty()) {
          const CharacterTable::Found& list = lists.front();
          b.note_reference(list.area).note_reference(list.grid).note_reference(list.count);
          rows_.add_part(b, pick);   // the prompt, and anything not the list's
          table_.emit(b, surface, list, "iw:characters", {}, &parts());
        } else {
          rows_.add_part(b, pick);
        }
        picking_ = true;
        continue;
      }
      rows_.add_part(b, part);
    }
    // Someone was picked: the list goes, and focus to what the pick brought (the effects, the options, the answer),
    // in this very render, so nothing on the way is read.
    if (was_picking_ && !picking_ && !after_pick_.empty()) focus_stop(core::Key(after_pick_));
    was_picking_ = picking_;
  }

 private:
  // "Will Accept", the number after it, the reasons as the row's tooltip; then the rest of the box (what a refusal
  // costs).
  void answer_row(core::GraphBuilder& b, Widget acceptance) {
    const Widget box = part(acceptance, "answer_chance");   // the outer box: its tooltip is the reasons
    if (box) {
      core::MessageBuilder m;
      for (Widget t : game::texts_under(box)) {
        const std::string s = game::speakable(game::raw_text(t));
        if (!s.empty()) m.list_item().fragment(s);
      }
      answer_ = m.build();
      if (!answer_.empty()) {
        game::Item item = rows_.item_of(box);
        item.kind = game::Kind::Text;
        item.button = false;
        RowExtras extras;
        extras.tooltip_from = box;
        rows_.add(b, item, answer_, extras);
      }
    }
    rows_.add_part(b, acceptance);
  }

  void effects(core::GraphBuilder& b, Widget part) {
    b.begin_stop("effects");
    if (const Widget tabs = Parts::optional(part, "interaction_effects_tabs")) rows_.add_part(b, tabs);   // only a maybe
    // each character's effects under "Effects on X", their portrait after them
    if (const Widget blocks = this->part(part, "affected_characters_accept")) {
      for (Widget block : game::shown_children(blocks)) {
        // the heading: the first unnamed text that is not someone's opinion ("Effects on you"; a block may have none)
        std::string heading;
        for (Widget t : game::texts_under(block)) {
          if (!game::name(t).empty()) break;
          const std::string said = game::speakable(game::raw_text(t));
          if (said.empty() || core::is_opinion(said)) continue;
          heading = said;
          b.note_reference(t);
          break;
        }
        if (!heading.empty()) {
          b.set_region(core::Key("iw:effects:" + game::path(rows_.surface().widget, block)));
          b.push_context(heading);
        }
        rows_.add_part(b, block, true);
        if (!heading.empty()) b.pop_context();
      }
    }
    b.set_region(core::Key());
    rows_.add_part(b, part);   // the other effects, and anything else in the box
  }

  void options(core::GraphBuilder& b, Widget part) {
    b.begin_stop("options");
    // the window's heading for them (an unnamed text over the list; often empty), else the mod's word
    std::string heading;
    for (Widget t : game::texts_under(part)) {
      if (!game::name(t).empty()) continue;
      if (game::first_where(game::parent(t), [](Widget w) { return game::is_button(w); })) break;   // an option's own name
      heading = game::speakable(game::raw_text(t));
      b.note_reference(t);
      break;
    }
    b.push_context(heading.empty() ? loc::text("section.options") : heading);
    // One of several (`exclusive_options`): each a round button the game draws filled or empty by its frame, which
    // only the frame tells (the chosen one is also disabled). Read where the frame can be; else as the rest.
    if (const Widget exclusive = Parts::optional(part, "exclusive_options");   // only an interaction with such options
        exclusive && !game::hidden(exclusive)) {
      int index = 0;
      for (Widget option : game::shown_children(exclusive)) {
        const Widget button = game::first_where(option, [](Widget w) { return game::is_button(w); });
        if (!button || !game::frame(button)) continue;   // left to the rest, read below
        add_radio(b, button, index++);
      }
    }
    rows_.add_part(b, part);
    b.pop_context();
  }

  // An option of several: its text, chosen or not (read live), its tooltip (on the row that holds it).
  void add_radio(core::GraphBuilder& b, Widget button, int index) {
    const Widget row = game::parent(button);
    std::string label;
    for (Widget t : game::texts_under(row)) {
      label = game::speakable(game::raw_text(t));
      if (!label.empty()) { b.note_reference(t); break; }
    }
    core::Screen* screen = this;
    auto chosen = [button] { return game::is_widget(button) && game::frame(button) == 2; };
    auto vt = controls::choice_option(
        [label] { return label; }, chosen,
        [button, chosen] {
          if (game::is_widget(button) && !chosen() && !game::disabled(button)) game::click(button);
        });
    vt->announcements.push_back(controls::disabled_part([button, chosen] {
      return !game::is_widget(button) || chosen() || !game::disabled(button);
    }));
    vt->on_tooltip = [screen, row] { ItemNodes::open_tooltip(*screen, row); };
    vt->announcements.push_back(controls::tooltip_part([row, label] { return ItemNodes::tooltip_summary(row, label); }));
    b.add_item(core::ControlId::referenced(button, core::Key("iw:option" + std::to_string(index))), vt);
  }

  WindowRows rows_{*this, "iw:"};
  CharacterTable table_{*this};
  bool picking_ = false;      // the window shows a list to pick someone from: focus lands on it
  bool was_picking_ = false;  // as of the last render
  std::string after_pick_;    // the stop focus goes to once someone is picked
  std::string answer_;        // the answer as this render read it
  std::string said_answer_;   // as the last render read it
};

}  // namespace

void register_interaction_window(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<InteractionWindowScreen>());
}

}  // namespace ck3::app
