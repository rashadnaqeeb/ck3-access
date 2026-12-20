// The Faith window (`faith_window` in `middle`, game/gui/window_faith.gui; Alt+R, or a faith's name). Known by its
// view, CFaithWindow.
//
// From the picture (2026-12-20, the walk save's Insularism): the header (the faith's name, "Branched Rite", "Your
// Rite", Go to player character, Close, Expand); the faith it belongs to ("Catholic Faith", its fervor "44%" with an
// arrow, Faith Details); the tabs Beliefs, Holy Orders and Holy Sites. Beliefs: Divergence 37% with a bar, Spiritual
// Fulfillment "Penitent" with a ring; the Head of Faith and the Head of Rite, each a portrait with buttons for the
// religious interactions and a coat of arms; "Core Tenets" over three cards; Sins and Virtues, two rows of trait
// icons; the doctrines under their headings (Main Doctrines six icons with their names; Special; Marriage, Crime and
// Clergy as pairs of a doctrine's kind and its value, "Marriage Type" over "Monogamous"); Modify Rite.
//
// The model: the faith (the header and the faith line), the tabs, then the open tab read down its tree
// (`read`): a text alone before a list heads it (a context, and a region for Ctrl+Up and Ctrl+Down); a card, a
// doctrine or a doctrine's kind and value one row, its words together, its tooltip on Space; a sin or a virtue by
// its tooltip, under "Sins" or "Virtues"; the heads of faith and rite as people under their words ("Head of
// Faith"). Holy Orders: each order (its rite's divergence named), then its leader, then its interactions. Holy
// Sites as the window's rows read them. The doctrines' grids are built whole (they sit in a scroll area).
#include <memory>
#include <string>

#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/graph_builder.h"
#include "core/game_text.h"
#include "core/message_builder.h"

namespace ck3::app {
namespace {

using game::Widget;

class FaithScreen : public ModelledScreen {
 public:
  FaithScreen() : ModelledScreen("faith", "middle", "faith_window") { known_by({"CFaithWindow"}); }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    rows_.begin(surface, current_frame());
    const Widget window = surface.widget;
    const Widget tabs = essential(window, "tabs");
    if (!tabs) return;
    const Widget column = game::parent(tabs);
    b.begin_stop("faith");
    bool past_tabs = false;
    for (Widget k : game::shown_children(column)) {
      if (k == tabs) {
        b.begin_stop("tabs");
        rows_.add_part(b, tabs);
        b.begin_stop("tab");
        b.set_region(core::Key("fa:top"));   // the rows above the first heading: Ctrl+Down leaves them
        past_tabs = true;
        continue;
      }
      if (!past_tabs) { rows_.add_part(b, k); continue; }
      // the doctrines' groups are fixed grids in a scroll area, built only where in view: built whole (a few each)
      for (Widget grid : game::all_where(k, [](Widget w) { return game::is_grid(w); })) game::build_whole(grid);
      read(b, k);
      if (heading_) { b.pop_context(); heading_ = false; }
      b.set_region(core::Key());
      rows_.add_part(b, k);   // what the reading below did not take
    }
  }

 private:
  static std::string said(Widget t) { return game::speakable(game::raw_text(t)); }

  // A box of the open tab, read down its tree. A text that is the only one among its box's children, with a list
  // after it, heads what follows (a context and a region), and so does a button with words before a list ("Main
  // Doctrines": View All Doctrines). A list of entries is read an entry a row; a portrait is a person under the
  // words of their box ("Head of Faith"); a row of trait icons (the sins, the virtues) each icon by its tooltip,
  // under its name; a box of words is read as the window's rows read it ("Divergence: 37%").
  void read(core::GraphBuilder& b, Widget box) {
    if (game::is_portrait(box)) return;
    const std::vector<Widget> portraits = game::portraits_under(box);
    if (portraits.size() == 1 && holds_caption(box, portraits.front())) { person(b, box, portraits.front()); return; }
    if (portraits.size() == 1 && game::parent(portraits.front()) == box) {   // a portrait's own box (a holy order's
      rows_.add_person(b, portraits.front(), box);                           // leader): their opinion is in it
      return;
    }
    if (is_sins_caption(box)) { for (Widget t : game::texts_under(box)) b.note_reference(t); return; }
    if (is_icon_row(box)) { icons(b, box); return; }
    if (is_entry_list(box)) {
      for (Widget k : game::shown_children(box)) entry(b, k);
      return;
    }
    if (is_label_pair(box)) { entry(b, box); return; }
    if (game::is_button(box)) { rows_.add_part(b, box); return; }
    const std::vector<Widget> kids = game::shown_children(box);
    int texts = 0;
    for (Widget k : kids) texts += game::is_text(k) ? 1 : 0;
    if (texts > 1) { rows_.add_part(b, box); return; }
    bool headed = false;   // a heading heads the rest of its own box
    for (std::size_t i = 0; i < kids.size(); ++i) {
      const Widget k = kids[i];
      bool list_after = false;
      for (std::size_t j = i + 1; j < kids.size() && !list_after; ++j)
        list_after = game::first_where(kids[j], [](Widget w) { return is_entry_list(w); }) != nullptr;
      if (game::is_text(k)) {
        if (list_after) headed = heading(b, k, said(k)) || headed;
        else rows_.add_part(b, k);
        continue;
      }
      if (game::is_button(k) && list_after) {
        const game::Item item = rows_.item_of(k);
        if (!item.label.empty()) {
          headed = heading(b, k, item.label) || headed;
          rows_.add(b, item, item.label);
        }
        continue;
      }
      read(b, k);
    }
    if (headed && heading_) {
      b.pop_context();
      b.set_region(core::Key("fa:after:" + game::path(rows_.surface().widget, box)));
      heading_ = false;
    }
  }

  bool heading(core::GraphBuilder& b, Widget w, const std::string& words) {
    if (words.empty()) return false;
    if (heading_) b.pop_context();
    b.set_region(core::Key("fa:heading:" + game::path(rows_.surface().widget, w)));
    b.push_context(words);
    heading_ = true;
    b.note_reference(w);
    return true;
  }

  // The game's names for the sins and the virtues (their game concepts, as the window prints them over the icons).
  static std::string concept_word(const char* name) {
    return game::speakable(game::localize(std::string("game_concept_") + name));
  }
  // The box of the two words over the icons: said with the icons instead.
  static bool is_sins_caption(Widget box) {
    const std::vector<Widget> texts = game::texts_under(box);
    if (texts.empty() || game::first_where(box, [](Widget w) { return game::is_button(w); })) return false;
    const std::string sins = concept_word("sins"), virtues = concept_word("virtues");
    for (Widget t : texts)
      if (said(t) != sins && said(t) != virtues) return false;
    return true;
  }

  void icons(core::GraphBuilder& b, Widget box) {
    const std::string name = game::name(box);
    const std::string caption = name == "sins" || name == "virtues" ? concept_word(name.c_str()) : std::string();
    if (!caption.empty()) b.push_context(caption);
    for (Widget k : game::shown_children(box)) rows_.add_tip(b, k);
    if (!caption.empty()) b.pop_context();
    b.note_reference(box);
  }

  // A person's box: the portrait, and beside it the words that say who they are here and their buttons.
  // (words of their own: not in their portrait's box, not a number, not on a button: a holy order's name is on the
  // order's button beside its leader)
  static bool holds_caption(Widget box, Widget portrait) {
    for (Widget t : game::texts_under(box)) {
      if (game::is_under(t, game::parent(portrait)) || core::is_number(said(t)) || said(t).empty()) continue;
      if (!game::first_where(box, [t](Widget w) { return game::is_button(w) && game::is_under(t, w); })) return true;
    }
    return false;
  }

  void person(core::GraphBuilder& b, Widget box, Widget portrait) {
    std::string caption;
    for (Widget t : game::texts_under(box)) {
      if (game::is_under(t, game::parent(portrait)) || game::first_where(box, [t](Widget w) {
            return game::is_button(w) && game::is_under(t, w);
          }))
        continue;
      const std::string s = said(t);
      if (s.empty() || core::is_number(s)) continue;
      caption = s;
      b.note_reference(t);
      break;
    }
    // their opinion is in the portrait's own box; the buttons beside them are rows of their own
    rows_.add_person(b, portrait, game::parent(portrait), caption);
    rows_.add_part(b, box);
  }

  // Trait icons in a row with no words (the sins, the virtues).
  static bool is_icon_row(Widget box) {
    const std::vector<Widget> kids = game::shown_children(box);
    if (kids.size() < 2 || !game::texts_under(box).empty()) return false;
    for (Widget k : kids)
      if (game::class_name(k) != "CPdxGuiIcon") return false;
    return true;
  }

  // A list of entries, each with words of its own (the tenets' cards, a group of doctrines): a grid or a flow of
  // children alike, each holding text, none a text itself.
  static bool is_entry_list(Widget box) {
    if (!game::is_grid(box) && game::class_name(box) != "CPdxGuiFlowContainer") return false;
    const std::vector<Widget> kids = game::shown_children(box);
    if (kids.empty() || (kids.size() == 1 && !game::is_grid(box))) return false;
    for (Widget k : kids)
      if (game::is_text(k) || game::texts_under(k).empty() || game::class_name(k) != game::class_name(kids.front()))
        return false;
    return true;
  }

  // A doctrine's kind over its value ("Marriage Type" over "Monogamous"), Spiritual Fulfillment over "Penitent": a box
  // of two texts, its other children empty spacers.
  static bool is_label_pair(Widget box) {
    int texts = 0;
    for (Widget k : game::shown_children(box)) {
      if (game::is_text(k)) { ++texts; continue; }
      if (!game::texts_under(k).empty() || game::first_where(k, [](Widget w) { return game::is_button(w); })) return false;
    }
    return texts == 2;
  }

  // One entry: its words together, its tooltip (on the entry's first widget that has one) on Space, Enter its button.
  void entry(core::GraphBuilder& b, Widget k) {
    if (!game::portraits_under(k).empty()) {   // a holy order: itself, then its leader, then the rest, each a row
      for (Widget c : game::shown_children(k)) read(b, c);
      rows_.add_part(b, k);
      return;
    }
    core::MessageBuilder m;
    Widget first = nullptr;
    std::string pending;   // a label ending in a colon is joined to what follows it ("Divergence: 37%")
    for (Widget t : game::texts_under(k)) {
      const std::string s = said(t);
      if (s.empty()) continue;
      if (!first) first = t;
      if (s.ends_with(':')) { pending += s + " "; continue; }
      m.list_item().fragment(pending + s);
      pending.clear();
    }
    if (!pending.empty()) m.list_item().fragment(pending.substr(0, pending.size() - 1));
    if (!first) { rows_.add_part(b, k); return; }
    const Widget button = game::first_where(k, [](Widget w) { return game::is_button(w); });
    RowExtras extras;
    extras.tooltip_from = rows_.tooltip_holder(k, 40);
    rows_.add(b, rows_.item_of(button ? button : first), m.build(), extras);
    b.note_reference(k);
  }

  bool heading_ = false;
  WindowRows rows_{*this, "fa:"};
};

}  // namespace

void register_faith(core::ScreenManager& screens) { screens.register_screen(std::make_unique<FaithScreen>()); }

}  // namespace ck3::app
