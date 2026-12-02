#pragma once
// What every screen modelled on one of the game's surfaces shares: it is up while its surface is, it is named by the
// window's own title, Escape goes to the game, and -- the reason this class exists -- IT FITS ITSELF TO WHAT THE GAME
// SHOWS, so a game patch or a mod of the game's interface costs comfort, never speech.
//
// A model finds its parts by the names the game's .gui files give them. A patch or a mod renames or removes a part,
// and the model then cannot read it. What that costs depends on the part (the user, 2026-12-01: a minor change by a
// mod must cost a row, not the window):
//  - an ESSENTIAL part (`need`, `essential`): the model cannot make sense of the window without it, and it is
//    dropped AT ONCE until its surface closes: the generic fallback (surface_screen.h) reads the surface instead,
//    flat and complete;
//  - any other part (`part`, `part_text`, `expect`): its row is left out and the model reads the rest;
//  - and whatever the model did not read at all (a control a mod added, or a renamed part's widget) is read after
//    the model's own stops, as the fallback reads it (the sweep: ModelledScreen::build).
// Either loss is logged once and listed in `core screens`, where the walk fails on it.
//
// Missing means NOT IN THE WINDOW AT ALL, hidden or shown. The game builds a window's widgets from its .gui file
// when it makes the window; what comes later is only a part being shown (a menu fading in, a page switching). A
// part the window has but does not show yet is waited for, for as long as it takes (waiting()): nothing is
// wrong, and no time limit guesses how long the game will be (.claude/rules/screens.md, "Wait for a thing"). A
// model that builds nothing has nothing to say yet; only a missing part means it does not fit.
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/surface_screen.h"
#include "core/graph_builder.h"

namespace ck3::app {

// THE WAY A MODEL FINDS A PART OF ITS WINDOW BY ITS .gui NAME, and what it found missing in one build. A modelled
// screen has one (ModelledScreen::parts()); a helper that builds a piece of a modelled window (MemoriesPart, the
// character window's parts) is handed it, so what it finds missing gives the window back to the fallback too.
// tools/lint.py fails a bare game::find in a modelled screen's file.
class Parts {
 public:
  // The visible part of that name under `under`, or null when the window has it but does not show it now (a
  // state: a dead character's date of death, a ruler's realm): nothing is wrong then. When the window does not
  // have it AT ALL, hidden or shown, it is lost (a game patch or a mod renamed it): what it gave is left out, the
  // model keeps the window, and the sweep reads whatever took its place.
  // Null `under` gives null and says nothing (what it is under was found missing already, or is hidden).
  game::Widget find(game::Widget under, std::string_view name);
  // The same for a part the model cannot read the window without, though it may be hidden now (a state): when the
  // window does not have it at all, the model gives the surface back.
  game::Widget essential(game::Widget under, std::string_view name);
  // The speakable text of find(under, name); empty when it is hidden, or not a text.
  std::string text(game::Widget under, std::string_view name);
  // The same, read even while it is hidden (a text the game fills in while its box is folded away).
  std::string text_any(game::Widget under, std::string_view name);
  // A part the model cannot read the window without: null and `waiting` when the window has it but does not show
  // it yet (asked again next render, however long), `missing` when the window has no such part.
  game::Widget need(game::Widget under, std::string_view name);
  // A part only some DLC, mod or game rule gives the window, or that the game builds only for some entries of a
  // list: null when it is not there, and nothing is wrong. Say beside the call why it may be absent.
  static game::Widget optional(game::Widget under, std::string_view name) {
    return under ? game::find(under, name) : nullptr;
  }
  // A part the window always has somewhere under `under`, hidden or shown, though any one entry may lack it (each
  // portrait's box is looked in with `optional`; the window as a whole must have the kind): lost when there is
  // none at all.
  void expect(game::Widget under, std::string_view name);
  // One of the game's surfaces (showing(), surface_screen.h), checked the same way: its widget null when it is not
  // showing now; lost when its layer has no child of that name at all.
  game::Surface surface(const std::string& layer, const std::string& name);
  // An essential `what` is not in the window at all; is in it but not shown yet; one of the two (`in_window`: a
  // find_any of it). A part that is not essential and not in the window at all: lost.
  void missing(std::string_view what);
  void waiting(std::string_view what);
  void lacking(std::string_view what, bool in_window) { in_window ? waiting(what) : missing(what); }
  void lost(std::string_view what);

  const std::string& missing_list() const { return missing_; }
  bool is_waiting() const { return !waiting_.empty(); }
  const std::string& lost_list() const { return lost_; }
  // Both, for a screen with no fallback (build_checked), where either costs the same.
  std::string all_lost() const { return missing_.empty() ? lost_ : lost_.empty() ? missing_ : missing_ + ", " + lost_; }
  void clear() { missing_.clear(); waiting_.clear(); lost_.clear(); }
  // What was last reported for a screen that keeps its window (build_checked), so a give-up is logged once.
  std::string reported;

 private:
  std::string missing_, waiting_, lost_;
};

// For a screen with no fallback to give its window to (the mod's own screens, the HUD's, a pop-up over the game):
// runs `model` with `parts`; when a part is missing or lost, the reading is built again behind a first row that says part
// of the screen could not be read (what could be read is still there), said once, and the give-up is logged once and listed in
// ModelledScreen::give_ups() (`core screens`; the walk fails on one). `key` is the screen's.
void build_checked(core::GraphBuilder& b, Parts& parts, std::string_view key, const std::function<void()>& model);
// THE SWEEP (ModelledScreen::sweeps below): after a model, every control of `surfaces` it did not read (no node refers
// to it, to a widget under it or to one above it, and it was not noted: GraphBuilder::note_reference) is read in a
// last stop, "Other", as the fallback reads it. `logged_last`: what it last logged, so each change is logged once.
void sweep(core::GraphBuilder& b, ItemNodes& nodes, const std::vector<game::Surface>& surfaces, std::string_view key,
           std::string& logged_last);
// Dev (`core sweep off|on`): the sweep left out, to measure what it costs a frame.
void set_sweeping(bool on);
// For what reads the game with no screen of its own (the announcer): when `parts` found something missing, logs it
// once and lists it in ModelledScreen::give_ups(). Whether anything is missing.
bool report_missing(Parts& parts, std::string_view key);

class ModelledScreen : public core::Screen {
 public:
  // `fixed_layer` 0: a window, stacked among the game's other windows in the game's own order. Otherwise a screen
  // of the front end, which is not a window, at that layer.
  ModelledScreen(std::string key, std::string layer, std::string surface, int fixed_layer = 0);

  std::string_view key() const override { return key_; }
  bool is_active() override;
  int layer() const override { return order_; }
  bool wrap() const override { return true; }
  // The window's own title (`header_text`), in the game's language.
  std::string screen_name() const override;
  // Escape is the window's own shortcut for closing: the game answers it.
  std::vector<core::ScreenAction> actions() override;
  void build(core::GraphBuilder& b) final;

  // Dev (`core fail_screen KEY`): the screen with this key reports a missing part in every build, to see it give up.
  static void fail_on_request(std::string key);
  // Every time a model gave its surface back since the core started: "settings: not found: tabs" (`core screens`
  // lists them; the walk fails on one).
  static const std::vector<std::string>& give_ups();
  // Whether the screen with this key has given its surface to the fallback now (until the surface closes).
  static bool given_up_now(std::string_view key);
  // The surface of view `cls` showing now (by the view where the game can say, else by `layer`/`name`); its widget
  // is null when it is not showing.
  static game::Surface surface_of(const std::string& cls, const std::string& layer, const std::string& name);
  // Whether the window of view `cls` shows now (by the view where the game can say, else by `layer`/`name`).
  static bool window_shown(const std::string& cls, const std::string& layer, const std::string& name);

 protected:
  // The screen's content, read from `surface` (checked: its widget is on screen).
  virtual void model(core::GraphBuilder& b, const game::Surface& surface) = 0;
  // More than the surface being up (a screen made of two surfaces).
  virtual bool ready(const game::Surface&) { return true; }
  // Of the windows of its views (known_by), which this screen reads: every one, unless it says otherwise (the event
  // screen for the windows no other event screen takes). The topmost it accepts is its surface.
  virtual bool accepts(const game::Surface&) const { return true; }
  // THE SWEEP: after the model, every control of the screen's surfaces that the model did not read (no node refers
  // to it, to a widget under it or to one above it, and the model did not note it: GraphBuilder::note_reference) is
  // read in a last stop, as the fallback reads it. In the game as it ships there is none (the walk and the replay
  // fail on one: it is logged); a control a mod adds, or a part a patch renamed, is read there. A model that reads
  // a list from the game's data, or leaves a control out on purpose, notes the widgets it accounts for.
  virtual bool sweeps() const { return true; }
  // A second surface this screen reads, to be taken from the fallback and given back with the first.
  void also_claim(std::string layer, std::string surface);
  // The game's views whose window this screen is ("CCharacterWindow"; game/views.h), the first the game answers for
  // winning (Save Game is CSaveGameWindow in a game, CFrontendIronmanSaveGameWindow in the front end). Known by its
  // view, the screen finds its surface by the game's own object, whatever a mod names the window or another window it
  // gives that name; where the game cannot say (the binding, an older snapshot), by the surface's name.
  void known_by(std::vector<std::string> view_classes);
  // A second surface this screen reads (also_claim), known by its view too.
  void also_known_by(std::string view_class, std::string layer, std::string surface);

  // The model's part finder (Parts above), and its calls by their old names.
  Parts& parts() { return parts_; }
  void missing(std::string_view what) { parts_.missing(what); }
  void waiting(std::string_view what) { parts_.waiting(what); }
  void lacking(std::string_view what, bool in_window) { parts_.lacking(what, in_window); }
  game::Widget need(game::Widget under, std::string_view name) { return parts_.need(under, name); }
  game::Widget essential(game::Widget under, std::string_view name) { return parts_.essential(under, name); }
  game::Widget part(game::Widget under, std::string_view name) { return parts_.find(under, name); }
  std::string part_text(game::Widget under, std::string_view name) { return parts_.text(under, name); }
  static game::Widget optional_part(game::Widget under, std::string_view name) { return Parts::optional(under, name); }
  // The screen's surface as last read; its widget is null when it is not showing.
  game::Surface surface_now() const;


 private:
  std::string key_, layer_name_, surface_name_;
  std::vector<std::pair<std::string, std::string>> claims_;
  std::vector<std::string> views_;   // known_by
  std::vector<std::string> also_views_;   // also_known_by
  std::vector<std::string> claim_views_;  // the view of each of claims_ known by one (also_known_by), else empty
  int fixed_layer_ = 0, order_ = 0;
  Parts parts_;                     // what the build in progress found missing
  ItemNodes sweep_nodes_{*this};    // the sweep's rows
  std::string swept_;               // what the sweep last logged
  bool given_up_ = false;           // until the surface closes
  std::vector<std::pair<std::string, game::Widget>> given_back_;   // its windows of views given to the fallback
};

}  // namespace ck3::app
