// The dynasty tree (`dynasty_tree_view` in `middle`, game/gui/window_dynasty_tree.gui; the house window's Open
// Dynasty Tree, CDynastyTreeView).
//
// From the picture (2026-12-21, the walk save, Dál gCais): a family tree on a pannable, zoomable sheet, the line from
// the top person shown down to the player's generation, each person a portrait over their name with a button that
// shows or hides their children and another that sets them as the tree's top (the top one's says "Expand to
// parent"); beside it the dynasty's coat of arms, name, renown, living members, Close, the splendor level, Pan to
// Dynasty Head and Beautify Deceased.
//
// The model, two stops. The tree: a tree of people (wotr-access's tree, as Alerts' groups of tips), each person read
// as anywhere else (WindowRows::person: name, age, relation, how they died, Space their tooltip, Enter their
// window, Backspace their interactions) with what marks them here (head of the dynasty or house, bastard, founder of
// a cadet house, of another dynasty); a person with children is a group whose opening and closing are the game's own
// show and hide (Right, Left), the children a frame later. "Expand to parent" is the tree's first row; the other
// people's "Hide rest of the tree" is left out (docs/questions.md). Focus lands on the player. The dynasty: the
// rest of the window as its rows read.
//
// Every generation is about four widgets deeper than the one above it, and a player's line runs thirty generations
// and more: each person is read from their own box, never by a walk from the window (whose depth is capped).
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "app/window_rows.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "game/gui.h"
#include "game/scan.h"
#include "game/text.h"

namespace ck3::app {
namespace {

using game::Widget;

constexpr int kMaxGenerations = 120;   // a guard against a broken tree, far past any dynasty's

bool is_item(Widget w) { return game::name(w) == "dynasty_tree_item"; }

class DynastyTreeScreen : public ModelledScreen {
 public:
  DynastyTreeScreen() : ModelledScreen("dynasty_tree", "middle", "dynasty_tree_view"), rows_(*this, "dt:") {
    known_by({"CDynastyTreeView"});
  }

  // The window's own heading ("Dál gCais Dynasty"): the first words of the box beside the tree that holds the
  // dynasty's renown (the founder's box in the tree has its own, inside the tree).
  std::string screen_name() const override {
    const Widget window = surface_now().widget;
    if (!game::is_widget(window)) return {};
    const Widget zoom = Parts::optional(window, "dynasty_zoom_area");
    for (Widget k : game::shown_children(window)) {
      if (zoom && (k == zoom || game::is_under(zoom, k))) continue;
      if (const Widget renown = Parts::optional(k, "dynasty_prestige")) {
        const std::vector<Widget> texts = game::texts_under(game::parent(renown));
        if (!texts.empty()) return game::label_of(texts.front());
      }
    }
    return {};
  }

 protected:
  void on_push() override {
    ModelledScreen::on_push();
    landing_ = Landing::Waiting;
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget window = surface.widget;
    const Widget zoom = essential(window, "dynasty_zoom_area");
    const Widget trees = zoom ? essential(zoom, "dynasty_tree") : nullptr;
    if (!trees) return;
    // (parts each person's box has, hidden or shown: a mod that drops one costs that word, not the tree)
    parts().expect(trees, "character_container");
    parts().expect(trees, "show_hide");
    rows_.begin(surface, current_frame());
    b.begin_stop("tree");
    b.entry_says_row_only();   // the player is thirty generations down: a landing says their row, not the line
    for (Widget top : game::shown_children(trees)) {
      if (!is_item(top)) continue;
      // the top person's "Expand to parent": the tree grows upward from here
      if (const Widget box = Parts::optional(top, "character_container"))
        for (const char* n : {"show_hide_parent", "show_hide_parent_player"})
          if (const Widget up = Parts::optional(box, n)) rows_.add_tip(b, up);
      person(b, top, 0, std::nullopt);
    }
    b.begin_stop("dynasty");
    for (Widget k : game::shown_children(window))
      if (!game::is_under(zoom, k) && k != zoom) rows_.add_part(b, k);
  }

 private:
  // One person and, under them while the game shows them, their children.
  void person(core::GraphBuilder& b, Widget item, int generation, const std::optional<core::ControlId>& parent) {
    if (generation > kMaxGenerations) return;
    const Widget box = Parts::optional(item, "character_container");
    if (!box) return;
    b.note_reference(box);
    // a dynasty's founder heads the tree with the dynasty's name, renown and motto in place of a portrait
    if (const Widget header = Parts::optional(box, "tree_header")) rows_.add_part(b, header);
    const std::vector<Widget> portraits = game::portraits_under(box);
    const Widget portrait = portraits.empty() ? nullptr : portraits.front();
    core::NodeVtablePtr vt = portrait ? rows_.person(b, portrait, box) : nullptr;
    core::ControlId id = rows_.id(rows_.item_of(vt ? portrait : box));
    if (!vt) {   // no portrait: the name under it
      const Widget title = Parts::optional(box, "title");
      if (!title) return;
      game::Item t = rows_.item_of(title);
      const std::string name = game::speakable(game::raw_text(title));
      if (name.empty()) return;
      vt = rows_.row(t, name);
      id = rows_.id(t);
    }
    marks(vt, box, portrait);
    // what is left out: the button that makes this person the tree's top (the top one's is the first row)
    for (const char* n : {"show_hide_parent", "show_hide_parent_player"})
      if (const Widget w = Parts::optional(box, n)) b.note_reference(w);
    // the player: where the tree opens, saying only their row (a landing says every group above it: thirty
    // generations). The game builds the tree over a few frames: when focus has landed elsewhere before the player
    // was there, it goes to them once, the first render they are in while the tree is the current screen (a render
    // made before it is, to see that the model fits, would move another screen's focus): first to their parent
    // without a word, then, a render later, to them, which says only their row.
    if (portrait && landing_ != Landing::Done && current_screen() == this && is_player(portrait)) {
      b.set_start(id);
      const std::optional<core::ControlId> at = focused_row();
      if (!at || *at == id) {
        landing_ = Landing::Done;   // the first landing is this render's start
      } else if (landing_ == Landing::Waiting && parent) {
        place_focus(*parent);
        landing_ = Landing::AtParent;
      } else {
        focus_row(id);
        landing_ = Landing::Done;
      }
    }

    const Widget toggle = Parts::optional(box, "show_hide");
    if (!toggle) {   // no children in the dynasty
      b.add_item(id, vt);
      return;
    }
    b.note_reference(toggle);
    // the children: the boxes of the same kind in this person's box, while the game shows them
    const Widget area = Parts::optional(item, "dynasty_tree_item_line_area");
    const std::vector<Widget> children =
        area ? game::all_where(area, [](Widget w) { return is_item(w); }, 8) : std::vector<Widget>{};
    const bool shown = !children.empty();
    const std::string open_key = game::path(rows_.surface().widget, item);
    // Opened or closed by the player: the game shows or hides the children a frame after the click; until then the
    // tree keeps the player's word (as Alerts' groups).
    if (!shown) closing_.erase(open_key);
    if (shown && !closing_.count(open_key)) open_.insert(open_key);
    if (!shown && !opening_.count(open_key)) open_.erase(open_key);
    if (shown) opening_.erase(open_key);
    vt->control_type = &core::controls::types::group;
    const game::Kept kept = game::keep(toggle);
    auto click = [kept] {
      if (const Widget t = game::still(kept); t && game::is_button(t) && !game::disabled(t)) game::click(t);
    };
    vt->on_expand = [this, open_key, click, shown] {
      open_.insert(open_key);
      if (!shown) { opening_.insert(open_key); click(); }
    };
    vt->on_collapse = [this, open_key, click, shown] {
      open_.erase(open_key);
      opening_.erase(open_key);
      if (shown) { closing_.insert(open_key); click(); }
    };
    const bool open = open_.count(open_key) != 0;
    b.begin_group(id, vt, open);
    if (open && !shown)
      b.add_label(core::ControlId::structural(core::Key("dt:" + open_key + "/wait")),
                  [] { return loc::text("screen.loading"); });
    if (open && shown)
      for (Widget child : children) person(b, child, generation + 1, id);
    b.end_group();
  }

  // What marks a person in the tree, after what the person's row says: the head of the dynasty or the house, a
  // bastard (each a picture with a tooltip by the portrait), the founder of a cadet house, one of another dynasty
  // (their coat of arms by the name).
  void marks(const core::NodeVtablePtr& vt, Widget box, Widget portrait) {
    std::vector<std::string> said;
    auto add = [&](Widget w) {
      if (!w) return;
      const std::string line = rows_.nodes().tip_line(game::path(rows_.surface().widget, w), w, rows_.frame());
      if (line.empty()) return;
      for (const std::string& s : said) if (s == line) return;
      said.push_back(line);
      vt->announcements.push_back(core::NodeAnnouncement{[line] { return line; }});
    };
    if (portrait)
      for (Widget icon : game::every_where(game::parent(portrait), [portrait](Widget w) {
             return game::class_name(w) == "CPdxGuiIcon" && game::name(w) != "is_dead" && !game::is_under(w, portrait);
           }, 6))
        add(icon);
    add(Parts::optional(box, "coa_house_small"));
    add(Parts::optional(box, "coa_dynasty_small"));
  }

  // Whether the portrait is the player's: the button by it that says so (`button_me`, which the game builds with no
  // name, its tooltip CV_TT_YOU).
  bool is_player(Widget portrait) {
    const std::string you = game::speakable(game::localize("CV_TT_YOU"));
    if (you.empty()) return false;
    for (Widget w : game::every_where(game::parent(portrait), [portrait](Widget x) {
           return game::is_button(x) && game::name(x).empty() && !game::is_under(x, portrait);
         }, 6))
      if (rows_.nodes().tip_line(game::path(rows_.surface().widget, w), w, rows_.frame()) == you) return true;
    return false;
  }

  WindowRows rows_;
  enum class Landing { Waiting, AtParent, Done };
  Landing landing_ = Landing::Waiting;   // focus going to the player since the tree opened
  std::set<std::string> open_;      // the people open in the tree, by their box's path
  std::set<std::string> opening_;   // opened by the player, not shown by the game yet
  std::set<std::string> closing_;   // closed by the player, still shown until the game's next frame
};

}  // namespace

void register_dynasty_tree(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<DynastyTreeScreen>());
}

}  // namespace ck3::app
