// Credits (two surfaces of `_layer_`: `JominiFrontEndCreditsView`, the screen with its Back button, and
// `JominiCreditsWindow`, the text and its Pause button; game/gui/credits_window.gui).
//
// From the picture: the whole screen is a painting; up its middle a column of text crawls by itself, the product's
// name very large, then departments in capitals, under each the roles in grey and under each role the names;
// portraits of some of the people stand to the left and right as the text passes, each with a name under it; in
// the bottom left corner Back and Pause.
//
// The text is one widget holding all of it, so the mod reads it whole and nothing has to be waited for: one row
// per name, the role, the department and the product read when focus crosses into them, `Ctrl+Up` / `Ctrl+Down`
// from department to department, and typing a name finds it. The portraits are pictures of people the text also
// names: not rows. Then Back and Pause, as on screen. The crawl is left running; it changes nothing that is read.
#include <memory>

#include "app/screens.h"
#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

constexpr const char* kLayer = "_layer_";
constexpr const char* kView = "JominiFrontEndCreditsView";
constexpr const char* kWindow = "JominiCreditsWindow";

class CreditsScreen : public core::Screen {
 public:
  std::string_view key() const override { return "credits"; }
  // Both parts: the game takes the text away a moment before the screen when it closes, and a screen left with
  // only Back would say "Back, button" on the way out.
  bool is_active() override { return showing(kLayer, kView).widget && showing(kLayer, kWindow).widget; }
  int layer() const override { return 1; }
  bool wrap() const override { return true; }
  // The game's word for it, the one on the main menu's button.
  std::string screen_name() const override { return game::speakable(game::localize("CREDITS")); }
  core::Key initial_focus_stop() const override { return core::Key("credits"); }
  // Escape is the Back button's own shortcut: the game answers it.
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [] { game::keys::pass_to_game(game::keys::Escape); }}};
  }

  void build(core::GraphBuilder& b) override {
    const game::Surface view = showing(kLayer, kView);
    const game::Surface window = showing(kLayer, kWindow);
    if (!game::is_widget(view.widget)) return;

    if (game::is_widget(window.widget)) {
      const Widget area = game::first_where(window.widget, [](Widget w) { return game::is_scroll_area(w); });
      // The credits are the scrolling area's one long text; the portraits' captions are short and come before it.
      Widget text = nullptr;
      std::size_t longest = 0;
      if (area) find_text(area, text, longest);
      if (text) add_credits(b, game::raw_text(text));
    }

    // Back, then Pause: the order they stand in.
    for (const game::Surface* s : {&view, &window}) {
      if (!game::is_widget(s->widget)) continue;
      for (const game::Item& item : game::items(s->widget)) {
        if (item.kind != game::Kind::Button || item.label.empty()) continue;
        b.begin_stop(core::Key("control:" + s->name + item.key));
        b.add_item(ItemNodes::id(item, "credits:" + s->name), nodes_.node(*s, item, item.label));
      }
    }
  }

 private:
  static void find_text(Widget w, Widget& best, std::size_t& longest, int depth = 0) {
    if (depth > 8 || game::hidden(w)) return;
    if (game::is_text(w)) {
      const std::size_t n = game::raw_text(w).size();
      if (n > longest) { longest = n; best = w; }
      return;
    }
    if (game::is_grid(w) || game::is_slider(w)) return;   // the portraits; the scroll bar
    for (Widget k : game::children(w)) find_text(k, best, longest, depth + 1);
  }

  void add_credits(core::GraphBuilder& b, const std::string& raw) {
    // The text is some thousands of lines and does not change: it is taken apart again only when it differs.
    if (raw != raw_) {
      raw_ = raw;
      lines_ = core::clean_game_text(raw).lines;
    }
    b.begin_stop("credits");
    std::vector<int> open;   // the heading levels of the contexts pushed, outermost first
    for (std::size_t i = 0; i < lines_.size(); i++) {
      const core::TextLine& line = lines_[i];
      if (line.text.empty()) continue;
      if (line.heading_level > 0) {
        while (!open.empty() && open.back() >= line.heading_level) { b.pop_context(); open.pop_back(); }
        // A department (or a product, which starts a department list of its own) is where Ctrl+Up / Ctrl+Down land.
        if (line.heading_level <= 2) b.set_region(core::Key("credits:section:" + std::to_string(i)));
        // A heading with nothing under it (a company's name over its people's roles, the first line of a heading
        // that runs over two) would never be read as a context: it is a row of its own.
        if (has_rows(i)) {
          b.push_context(line.text);
          open.push_back(line.heading_level);
          continue;
        }
      }
      const std::string name = line.text;
      b.add_item(core::ControlId::structural(core::Key("credits:line:" + std::to_string(i))),
                 controls::text([name] { return name; }));
    }
    for (std::size_t i = 0; i < open.size(); i++) b.pop_context();
  }

  // Whether a plain line comes under heading `i` before the next heading of its level or above.
  bool has_rows(std::size_t i) const {
    for (std::size_t k = i + 1; k < lines_.size(); k++) {
      if (lines_[k].text.empty()) continue;
      if (lines_[k].heading_level == 0) return true;
      if (lines_[k].heading_level <= lines_[i].heading_level) return false;
    }
    return false;
  }

  ItemNodes nodes_{*this};
  std::string raw_;
  std::vector<core::TextLine> lines_;
};

}  // namespace

void register_credits(core::ScreenManager& screens) {
  claim(kLayer, kView);
  claim(kLayer, kWindow);
  screens.register_screen(std::make_unique<CreditsScreen>());
}

}  // namespace ck3::app
