// Modify Vassal Contract (`modify_vassal_contract_interaction_window` in `middle`,
// game/gui/interaction_modify_vassal_window.gui; the interaction on a vassal, CModifySubjectContractInteractionWindow).
//
// From the picture: the header ("Feudal Contract"); on the left the contract as a paper: "Feudal Taxes" over five
// levels (Exempt to Extortionate; the current one marked, those not adjacent to it disabled), "Feudal Levies" the
// same, "Special Contract" with three radio choices, then four rights each a heading over one check box
// ("Succession Rights", "Forced Partition"), the two signatures each after its house's coat of arms, and Reset. On the
// right the vassal (portrait with opinion, realm's coat of arms) and "Modifying the Contract of ...", whether the
// contract changed, "Tax Level" and "Levies Level" with their bars, the vassal's opinion, Use a Hook, a note, and the
// confirm.
//
// The model: a stop for the contract, a stop for the result. Each heading a context and a region over what follows it
// (WindowRows::add_sectioned_part); the vassal a person card; a level's name and its bar's number one row ("Tax
// Level, +0.16", Space the bar's breakdown); a signature's words before its coat of arms.
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/game_text.h"
#include "core/graph_builder.h"
#include "game/gui.h"
#include "game/scan.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

class SubjectContractScreen : public ModelledScreen {
 public:
  SubjectContractScreen()
      : ModelledScreen("subject_contract", "middle", "modify_vassal_contract_interaction_window"), rows_(*this, "sc:") {
    known_by({"CModifySubjectContractInteractionWindow"});
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget header = essential(window, "header");
    const Widget contract = essential(window, "obligation_level_negotiation");
    if (!header || !contract) return;
    rows_.begin(surface, current_frame());
    const Widget result = part(window, "contract_result_info");

    WindowRows::Sections hooks;
    hooks.read = [this](core::GraphBuilder& gb, Widget k) { return read(gb, k); };

    b.begin_stop("contract");
    rows_.add_part(b, header);
    b.note_reference(header);
    rows_.add_sectioned_part(b, contract, hooks);
    b.set_region(core::Key());
    if (result) {
      b.begin_stop("result");
      rows_.add_sectioned_part(b, result, hooks);
      b.set_region(core::Key());
    }
    // what a mod adds beside the two
    for (Widget k : game::shown_children(game::parent(contract)))
      if (k != contract && k != result) rows_.add_part(b, k);
  }

 private:
  bool read(core::GraphBuilder& b, Widget k) {
    if (game::name(k) == "vassal_profile") return profile(b, k);
    // whether the proposal changes anything ("This is the current Vassal Contract and Obligations"): a line, not a
    // heading over what follows
    if (game::name(k) == "no_effect_notice") return rows_.add_part(b, k), true;
    return signatures(b, k) || level(b, k);
  }

  // The vassal: a person card (their opinion, their realm's coat of arms), the words beside it; their realm's coat of
  // arms shown twice, read once.
  bool profile(core::GraphBuilder& b, Widget box) {
    const std::vector<Widget> people = game::portraits_under(box);
    if (people.empty()) return false;
    const Widget portrait = people.front();
    Widget card = portrait;
    while (game::parent(card) && game::parent(card) != box) card = game::parent(card);
    if (!rows_.add_card(b, portrait, card)) return false;
    for (Widget coat : game::all_where(box, game::is_coat_of_arms)) b.note_reference(coat);
    rows_.add_part(b, box);
    return true;
  }

  // The signatures: each a house's coat of arms then the words ("The Liege, Petty King Murchad of House Briain"); read
  // words first, then the coat of arms that goes with them. A box of texts each following a wordless button (a house's arms
  // are a button group without the coa_overlay of a title's, so not game::is_coat_of_arms).
  bool signatures(core::GraphBuilder& b, Widget box) {
    if (game::is_text(box) || game::is_button(box)) return false;
    const std::vector<Widget> kids = game::shown_children(box);
    std::vector<std::pair<Widget, Widget>> signed_;  // the words, their coat of arms
    Widget coat = nullptr;
    for (Widget k : kids) {
      if (game::is_text(k) && !game::is_button(k)) {
        if (!coat) return false;
        signed_.emplace_back(k, coat);
        coat = nullptr;
      } else if (game::texts_under(k).empty() && game::first_where(k, [](Widget w) { return game::is_button(w); })) {
        coat = k;
      } else if (!game::texts_under(k).empty()) {
        return false;
      }
    }
    if (signed_.size() < 2 || coat) return false;
    for (const auto& [words, arms] : signed_) {
      rows_.add_part(b, words);
      rows_.add_part(b, arms);
    }
    return true;
  }

  // A level's name over its bar ("Tax Level", "+0.16"): one row, Space the bar's tooltip (the breakdown); the picture
  // beside the bar (a button with nothing to say) is not a row.
  bool level(core::GraphBuilder& b, Widget box) {
    if (game::is_text(box) || game::is_button(box)) return false;
    const std::vector<Widget> texts = game::texts_under(box);
    if (texts.size() != 2 || game::parent(texts[0]) != box) return false;
    const std::string name = said(texts[0]), value = said(texts[1]);
    if (name.empty() || !core::is_number(value)) return false;
    for (Widget k : game::all_where(box, game::is_button))
      if (game::texts_under(k).empty()) b.note_reference(k);
    RowExtras extras;
    extras.tooltip_from = rows_.tooltip_holder(game::parent(texts[1]), 8);
    b.note_reference(texts[0]);
    rows_.add(b, rows_.item_of(texts[1]), name + ", " + value, extras);
    return true;
  }

  WindowRows rows_;
};

}  // namespace

void register_subject_contract(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<SubjectContractScreen>());
}

}  // namespace ck3::app
