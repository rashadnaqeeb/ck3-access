// A holy site's window (`holy_site_window` in `middle`, game/gui/window_holy_site.gui; View Holy Site on the faith
// window's Holy Sites tab, CHolySiteWindow).
//
// From the picture: the header with the barony's coat of arms; the holder (a faith's icon and the realm's coat of
// arms, the box's tooltip saying who holds it), the site's name with Go to location and "Eminent Holy Site for
// Catholicism", a round button with the number of artifacts that could be enshrined (it opens the inventory beside
// the window); the special building ("Saint Peter's Basilica", "Special District", "Not yet built"); "Enshrined
// Artifacts" over three slots (an artifact or an empty Holy Relic Slot) and a bar of rarity levels with "Total
// Artifact Rarity Levels: 8"; "Effects" over who gets what; "Holy Site for Faiths (4)" and "Holy Site for inactive
// Faiths (14)" over the faiths, each its name and its religion; the decisions (Demote, Elevate, Abandon, Adopt).
//
// The model: a stop for the window, a stop for the inventory while it shows (focus goes to it and back). The
// faith's icon named by the holder's tooltip; the name and type one row (Space: the type's tooltip); the count
// named by its button's tooltip ("Enshrinable Artifacts, 0"); a box of a few short words one row ("Saint Peter's
// Basilica, Special District, Not yet built"; "Catholicism (Eminent), Christian Faith"); an enshrined artifact
// named by its tooltip; a heading over what follows it a context and a region.
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/app.h"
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
bool has_button(Widget w) { return game::first_where(w, [](Widget k) { return game::is_button(k); }) != nullptr; }

// A few short words with nothing to press: one row of them.
bool is_line(Widget w) {
  if (game::is_text(w) || game::is_button(w) || has_button(w)) return false;
  const std::vector<Widget> texts = game::texts_under(w);
  if (texts.size() < 2 || texts.size() > 3) return false;
  for (Widget t : texts)
    if (said(t).size() > 80) return false;
  return true;
}

class HolySiteScreen : public ModelledScreen {
 public:
  HolySiteScreen() : ModelledScreen("holy_site", "middle", "holy_site_window"), rows_(*this, "hs:") {
    known_by({"CHolySiteWindow"});
  }

 protected:
  void on_update() override {
    if (!was_open_) back_ = focused_row();
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget header = essential(window, "header");
    const Widget slots = essential(window, "holy_site_slots");
    if (!header || !slots) return;
    rows_.begin(surface, current_frame());

    // the window's box (the header's) and the inventory beside it in the same frame (shown while open)
    const Widget main = game::parent(header);
    Widget inventory = nullptr;
    for (Widget k : game::shown_children(game::parent(main)))
      if (k != main && !game::texts_under(k).empty()) inventory = k;

    b.begin_stop("site");
    rows_.add_part(b, header);
    b.note_reference(header);
    for (Widget coat : game::all_where(header, game::is_coat_of_arms)) b.note_reference(coat);   // the barony's, no tooltip
    walk(b, game::parent(header), header);
    b.set_region(core::Key());

    const bool open = inventory != nullptr;
    if (open) {
      b.begin_stop("inventory");
      walk(b, inventory, nullptr);
      b.set_region(core::Key());
      if (!was_open_) focus_stop(core::Key("inventory"));
    } else if (was_open_ && back_) {
      focus_row(*back_);
    }
    was_open_ = open;
  }

 private:
  std::string tip(Widget w) { return rows_.nodes().tip_line(game::path(rows_.surface().widget, w), w, rows_.frame()); }

  // Whether `w` holds something read here other than as add_part reads it.
  bool special(Widget w) {
    if (game::is_text(w) || game::is_button(w)) return false;
    if (game::name(w) == "holy_site_slots" || is_line(w)) return true;
    for (Widget k : game::shown_children(w))
      if (game::name(k) == "faith_button" || special(k)) return true;
    const std::vector<Widget> kids = game::shown_children(w);
    for (Widget k : kids)
      if (heading_text(k) && later_words(kids, k)) return true;
    return false;
  }

  // A heading: a text alone (or alone in its box, nothing to press) with words after it in a later child.
  static Widget heading_text(Widget k) {
    if (game::is_button(k)) return nullptr;
    const std::vector<Widget> texts = game::is_text(k) ? std::vector<Widget>{k} : game::texts_under(k);
    if (texts.size() != 1 || has_button(k)) return nullptr;
    const std::string s = said(texts.front());
    // not a long line of effects, nor a sentence ("You have no artifacts that can be enshrined here.")
    return !s.empty() && s.size() <= 60 && !game::ends_sentence(s) ? texts.front() : nullptr;
  }

  void walk(core::GraphBuilder& b, Widget w, Widget skip) {
    const std::vector<Widget> kids = game::shown_children(w);
    bool headed = false;
    for (Widget k : kids) {
      if (k == skip) continue;
      if (heading_text(k) && later_words(kids, k) && !is_line(k)) {
        const Widget t = heading_text(k);
        if (headed) b.pop_context();
        headed = !said(t).empty();
        b.note_reference(t);
        if (headed) {
          b.set_region(core::Key("hs:heading:" + game::path(rows_.surface().widget, t)));
          b.push_context(said(t));
        }
      } else if (game::name(k) == "faith_button") {
        faith(b, k);
      } else if (game::name(k) == "holy_site_slots") {
        for (Widget slot : game::shown_children(k)) artifact(b, slot);
        b.note_reference(k);
      } else if (is_line(k)) {
        line(b, k);
      } else if (titled(b, k)) {
      } else if (special(k)) {
        walk(b, k, nullptr);
      } else {
        rows_.add_part(b, k);
      }
    }
    if (headed) b.pop_context();
  }

  static bool later_words(const std::vector<Widget>& kids, Widget k) {
    bool after = false;
    for (Widget o : kids) {
      if (o == k) { after = true; continue; }
      if (after && !game::texts_under(o).empty()) return true;
    }
    return false;
  }

  // The holder's faith: its icon, named by the tooltip of the box it is in (FAITH_HOLY_SITE_HOLDER_TOOLTIP: the
  // realm, the ruler, then their faith, "Faith: Catholicism"); Enter its faith.
  void faith(core::GraphBuilder& b, Widget button) {
    const Widget box = game::parent(button);
    const std::vector<core::TextLine>& lines =
        rows_.nodes().tip_text_lines(game::path(rows_.surface().widget, box), box, rows_.frame());
    const std::string label = lines.size() >= 3 ? lines[2].text : lines.empty() ? std::string() : lines[0].text;
    if (label.empty()) { rows_.add_part(b, button); return; }
    RowExtras extras;
    extras.tooltip_from = box;
    extras.named_from = label;
    rows_.add(b, rows_.item_of(button), label, extras);
  }

  // A few short words, one row ("Saint Peter's Basilica, Special District, Not yet built"); a label ending in a
  // colon runs into its value ("Total Artifact Rarity Levels: 8"). Space the first word's tooltip or the box's.
  void line(core::GraphBuilder& b, Widget box) {
    const std::vector<Widget> texts = game::texts_under(box);
    std::string label;
    for (Widget t : texts) {
      const std::string s = said(t);
      if (s.empty()) continue;
      if (!label.empty()) label += label.back() == ':' ? " " : ", ";
      label += s;
      b.note_reference(t);
    }
    RowExtras extras;
    if (const Widget holder = rows_.tooltip_holder(box, 12); holder && holder != texts.front())
      extras.tooltip_from = holder;
    rows_.add(b, rows_.item_of(texts.front()), label, extras);
  }

  // A box with its own tooltip around words and a button (the site's name and type, Go to location): the words one
  // row, Space the box's tooltip; then the button. A button whose only words are a number (the artifacts that
  // could be enshrined): named by its tooltip, "Enshrinable Artifacts, 0".
  bool titled(core::GraphBuilder& b, Widget k) {
    const std::vector<Widget> texts = game::texts_under(k);
    if (game::is_button(k)) {
      if (texts.size() != 1 || !core::is_number(said(texts.front()))) return false;
      const std::string name = tip(k);
      if (name.empty()) return false;
      RowExtras extras;
      extras.named_from = name;
      b.note_reference(texts.front());
      rows_.add(b, rows_.item_of(k), name + ", " + said(texts.front()), extras);
      return true;
    }
    if (game::is_text(k) || texts.empty() || !has_button(k)) return false;
    const std::string name = tip(k);
    if (name.empty()) return false;
    std::string label;
    for (Widget t : texts) {
      const std::string s = said(t);
      if (s.empty()) continue;
      if (!label.empty()) label += ", ";
      label += s;
      b.note_reference(t);
    }
    RowExtras extras;
    extras.tooltip_from = k;
    rows_.add(b, rows_.item_of(texts.front()), label, extras);
    rows_.add_part(b, k);   // the buttons
    return true;
  }

  // An enshrined artifact: named by its tooltip's lines (after a lone dash: its kind and rarity, "Illustrious
  // Pedestal Item", then its name), its own words after (the rarity's levels, "IV"); Enter selects it. An empty slot:
  // its tooltip, "Holy Relic Slot".
  void artifact(core::GraphBuilder& b, Widget slot) {
    const Widget filled = game::first_where(slot, [](Widget w) { return game::name(w) == "enshrined_artifact_button"; });
    if (!filled) { rows_.add_part(b, slot); return; }
    const std::vector<core::TextLine>& lines =
        rows_.nodes().tip_text_lines(game::path(rows_.surface().widget, filled), filled, rows_.frame());
    // the lines: the rarity's levels ("IV"), a dash, the kind, the name
    std::vector<std::string> named;
    std::size_t from = 0;
    for (std::size_t i = 0; i < lines.size(); ++i)
      if (lines[i].text == "-") from = i + 1;
    for (std::size_t i = from; i < lines.size() && named.size() < 2; ++i)
      if (!lines[i].text.empty()) named.push_back(lines[i].text);
    std::string label = named.size() == 2 ? named[1] + ", " + named[0] : (named.empty() ? std::string() : named[0]);
    const std::string level = rows_.nodes().label(rows_.item_of(filled), rows_.frame());
    if (!level.empty() && level.size() <= 4 && level != label) label += ", " + level;   // "IV"
    if (label.empty()) { rows_.add_part(b, slot); return; }
    RowExtras extras;
    if (named.size() == 2) extras.named_from = named[1];
    rows_.add(b, rows_.item_of(filled), label, extras);
    for (Widget k : game::all_where(filled, game::is_button))
      if (k != filled && !game::disabled(k) && !tip(k).empty()) rows_.add_tip(b, k);   // Remove, when it can
    b.note_reference(slot);
  }

  WindowRows rows_;
  bool was_open_ = false;
  std::optional<core::ControlId> back_;   // the row focus was on when the inventory opened
};

}  // namespace

void register_holy_site(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<HolySiteScreen>());
}

}  // namespace ck3::app
