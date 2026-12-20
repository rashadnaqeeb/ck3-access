// The Inventory window (`inventory_view` in `middle`, game/gui/window_inventory.gui; Inventory in the character
// window, CInventoryView).
//
// From the picture: the header; on the left, under "Your equipped Inventory Artifacts", the Antiquarian's portrait
// (Royal Court) and a slot for each kind of artifact (Crown, Journal, Regalia, Weapon, Armor, Brooch, three
// Trinkets), each its name over the artifact in it or an empty frame, a badge with the number of new artifacts that
// fit it, the years before it decays, and on a filled slot a small unequip button; under them Ask to Sanctify, Court
// Artifacts, My Claims, Commission Artifact. On the right "Select Artifact", tabs by kind (All, then icon-only tabs
// with a count), the sort order and a sort dropdown, and the artifacts: each a card (the whole card a button that
// equips it, pressed in while equipped), "Equipped" or "New", its kind and rarity ("Masterwork Headgear"), its name,
// its years, and round buttons (Reforge or Repair, Destroy, Details).
//
// The model: a stop for the slots (the Antiquarian as a person or the empty position; each slot one row: its name,
// the artifact in it, "New 1", its years; Enter presses the slot, Space its artifact's tooltip; Unequip after it),
// then the buttons under them; a stop for the artifacts (the tabs named by their tooltips with their counts, the
// sort, then each artifact a region: its row, "name, kind, Equipped, years", Enter the card, then its buttons).
#include <memory>
#include <string>
#include <vector>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/game_text.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "core/message_builder.h"
#include "game/gui.h"
#include "game/scan.h"

namespace ck3::app {
namespace {

using game::Widget;

std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

Widget child_named(Widget w, std::string_view name) {
  for (Widget k : game::shown_children(w))
    if (game::name(k) == name) return k;
  return nullptr;
}

class InventoryScreen : public ModelledScreen {
 public:
  InventoryScreen() : ModelledScreen("inventory", "middle", "inventory_view"), rows_(*this, "inv:") {
    known_by({"CInventoryView"});
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget left = essential(window, "left side");
    const Widget right = essential(window, "right_side");
    if (!left || !right) return;
    rows_.begin(surface, current_frame());

    b.begin_stop("slots");
    if (const Widget header = part(window, "header")) {
      rows_.add_part(b, header);
      b.note_reference(header);
    }
    // "Your equipped Inventory Artifacts": the stop's context
    std::string context;
    if (const Widget top = part(left, "equipped_inventory_artifacts_top_bar")) {
      for (Widget t : game::texts_under(top)) context = said(t);
      b.note_reference(top);
    }
    if (!context.empty()) b.push_context(context);
    // the Antiquarian (a court position: Royal Court only)
    if (const Widget antiquarian = Parts::optional(left, "antiquarian")) {
      antiquarian_row(b, antiquarian);
      b.note_reference(antiquarian);
    }
    for (Widget slot : game::every_where(left, [](Widget w) { return is_slot(w); })) slot_row(b, slot);
    rows_.add_part(b, left);   // Ask to Sanctify, Court Artifacts, My Claims, Commission Artifact
    if (!context.empty()) b.pop_context();

    b.begin_stop("artifacts");
    std::string select;
    if (const Widget bar = part(right, "equip_artifacts_top_bar")) {
      for (Widget t : game::texts_under(bar))
        if (game::parent(t) == bar) { select = said(t); b.note_reference(t); }
    }
    if (!select.empty()) b.push_context(select);
    // the kinds' tabs: icon-only buttons with a count, named by their tooltips ("Crown Artifacts, 1")
    if (const Widget tabs = part(right, "artifact_slot_tabs"))
      for (Widget tab : game::all_where(tabs, [](Widget w) { return game::is_button(w); })) tab_row(b, tab);
    // the other lists' titles (Court Artifacts, Artifact Claims), shown in place of the tabs
    for (const char* bar : {"court_artifacts_top_bar", "claims_top_bar"})
      if (const Widget top = part(right, bar)) rows_.add_part(b, top);
    if (const Widget sorting = part(right, "artifact_sorting")) {
      if (const Widget order = part(sorting, "sort_order")) rows_.add_part(b, order);
      if (const Widget sort = part(sorting, "sort_artifacts")) sort_row(b, sort);
      rows_.add_part(b, sorting);
    }
    // the list showing (the equippable artifacts, the court's, or the claims)
    for (Widget entry : game::every_where(right, [](Widget w) { return is_artifact_entry(w); })) artifact(b, entry);
    b.set_region(core::Key());
    rows_.add_part(b, right);   // the claims, an empty list's words
    if (!select.empty()) b.pop_context();
  }

 private:
  // A slot: a box with its name and the slot's button (empty or the artifact in it) among its children.
  static bool is_slot(Widget w) {
    return child_named(w, "empty_slot_button") || child_named(w, "equipped_artifact_button");
  }

  // An artifact's card in a list: its box holds the "round_buttons" (Reforge, Destroy, Details).
  static bool is_artifact_entry(Widget w) {
    return game::find_any(w, "round_buttons") && game::parent(game::find_any(w, "round_buttons")) == w;   // lint: any (a test of the card's shape)
  }

  void slot_row(core::GraphBuilder& b, Widget slot) {
    const Widget filled = child_named(slot, "equipped_artifact_button");
    const Widget empty = child_named(slot, "empty_slot_button");
    const Widget press = filled ? filled : empty;
    core::MessageBuilder m;
    for (Widget k : game::shown_children(slot))
      if (game::is_text(k)) m.list_item().fragment(said(k));
    RowExtras extras;
    extras.tooltip_from = press;
    if (filled) {
      // the artifact in it: its tooltip's second line is its name (the first its kind, "Weapon", "Masterwork Headgear")
      const std::vector<core::TextLine>& lines =
          rows_.nodes().tip_text_lines(game::path(rows_.surface().widget, filled), filled, rows_.frame());
      const std::string name = lines.size() > 1 ? lines[1].text : std::string();
      m.list_item().fragment(name);
      extras.named_from = name;
    }
    // the badge of new artifacts for the slot ("1"), said with the game's word for a new artifact
    for (Widget k : game::shown_children(slot)) {
      if (k == press || !game::is_button(k)) continue;
      const std::vector<Widget> texts = game::texts_under(k);
      if (texts.size() == 1 && core::is_number(said(texts.front()))) {
        m.list_item().fragment(game::speakable(game::localize("NEW_ARTIFACT")) + " " + said(texts.front()));
        b.note_reference(k);
      }
    }
    // the years before it decays (shown when it is worn down)
    for (Widget k : game::shown_children(slot))
      if (!game::is_text(k) && !game::is_button(k))
        for (Widget t : game::texts_under(k)) m.list_item().fragment(said(t));
    game::Item item = rows_.item_of(press);
    item.kind = game::Kind::Button;
    item.button = true;
    rows_.add(b, item, m.build(), extras);
    if (filled)
      if (const Widget unequip = game::find(filled, "unequip_button")) rows_.add_tip(b, unequip);   // lint: any (shown only on a filled slot)
    b.note_reference(slot);
  }

  // The Antiquarian: the person holding the position, under its name; else the position's name, Enter its picture
  // (which opens the appointment), Space what the position does.
  void antiquarian_row(core::GraphBuilder& b, Widget box) {
    std::string caption;
    for (Widget t : game::texts_under(box)) caption = said(t);
    const std::vector<Widget> people = game::portraits_under(box);
    if (people.empty()) return;
    // an empty position shows the unknown head's glow in place of a person (whose tooltip names the position)
    const bool empty = game::first_where(box, [](Widget w) { return game::name(w) == "portrait_unknown_head_small_glow"; });
    if (!empty && rows_.add_person(b, people.front(), box, caption)) return;
    game::Item item = rows_.item_of(people.front());
    item.kind = game::Kind::Button;
    item.button = true;
    RowExtras extras;
    extras.named_from = caption;
    rows_.add(b, item, caption.empty() ? item.label : caption, extras);
  }

  void tab_row(core::GraphBuilder& b, Widget tab) {
    const std::vector<Widget> texts = game::every_where(tab, [](Widget w) { return game::is_text(w); });
    bool numbers = !texts.empty();
    for (Widget t : texts) numbers = numbers && (said(t).empty() || core::is_number(said(t)));
    if (!numbers) { rows_.add_part(b, tab); return; }   // "All, 3": words of its own
    const std::string name = rows_.nodes().tip_line(game::path(rows_.surface().widget, tab), tab, rows_.frame());
    core::MessageBuilder m;
    m.list_item().fragment(name);
    for (Widget t : texts) m.list_item().fragment(said(t));
    RowExtras extras;
    extras.named_from = name;
    game::Item item = rows_.item_of(tab);
    rows_.add(b, item, m.build(), extras);
    b.note_reference(tab);
  }

  // The sort dropdown has no caption on screen: the game's own "Sort by".
  void sort_row(core::GraphBuilder& b, Widget sort) {
    game::Item item = rows_.item_of(sort);
    rows_.add(b, item, game::speakable(game::localize("sort_by")));
    b.note_reference(sort);
  }

  // An artifact: a region, its row (its name, kind, Equipped or New, years; Enter the card, which equips it), then
  // its buttons.
  void artifact(core::GraphBuilder& b, Widget entry) {
    b.set_region(core::Key("inv:artifact:" + game::path(rows_.surface().widget, entry)));
    Widget card = nullptr;
    for (Widget k : game::shown_children(entry))
      if (game::is_button(k)) { card = k; break; }
    core::MessageBuilder m;
    std::vector<Widget> said_texts;
    if (const Widget text = part(entry, "text")) {
      const std::vector<Widget> texts = game::texts_under(text);
      // the kind first in the box, then the name, then the years
      if (texts.size() >= 2) m.list_item().fragment(said(texts[1]));
      if (!texts.empty()) m.list_item().fragment(said(texts[0]));
      for (std::size_t i = 2; i < texts.size(); ++i) m.list_item().fragment(said(texts[i]));
      b.note_reference(text);
    }
    if (const Widget status = Parts::optional(entry, "equip_status")) {   // shown only while equipped
      for (Widget t : game::texts_under(status)) m.list_item().fragment(said(t));
      b.note_reference(status);
    }
    if (const Widget icon = part(entry, "icon")) {   // "New"
      for (Widget t : game::texts_under(icon)) m.list_item().fragment(said(t));
      b.note_reference(icon);
    }
    if (card) {
      game::Item item = rows_.item_of(card);
      item.kind = game::Kind::Button;
      item.button = true;
      RowExtras extras;
      extras.tooltip_from = card;
      rows_.add(b, item, m.build(), extras);
      b.note_reference(card);
    }
    rows_.add_part(b, entry);
  }

  WindowRows rows_;
};

}  // namespace

void register_inventory(core::ScreenManager& screens) { screens.register_screen(std::make_unique<InventoryScreen>()); }

}  // namespace ck3::app
