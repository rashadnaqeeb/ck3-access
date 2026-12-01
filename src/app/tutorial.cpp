// The tutorial and advice window (`tutorial_window` in the tutorial layer, game/gui/window_tutorial.gui), which the
// Advice alerts and the tutorial open: named by the lesson's step ("Encyclopedia"), then the step's text and
// instructions, then the way on (I Understand, or Next), the other ways (Back, Repeat, Skip Lesson) and Read Later.
// (In debug mode the game also shows the step's key and a Debug button under the name; a player never sees them.)
#include "app/modelled_screen.h"
#include "app/screens.h"

namespace ck3::app {
namespace {

using game::Widget;

class TutorialScreen : public ModelledScreen {
 public:
  TutorialScreen() : ModelledScreen("tutorial", "tutorial", "tutorial_window") { known_by({"CTutorialWindow"}); }
  std::string screen_name() const override {
    const game::Surface s = surface_now();
    if (!game::is_widget(s.widget)) return {};
    for (const game::Item& item : game::items(s.widget))
      if (!item.button && !item.label.empty()) return item.label;   // the step's name comes first
    return {};
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget next = need(surface.widget, "tutorial_highlight_next_button");
    if (!next) return;
    const Widget close = part(surface.widget, "button_close");
    std::vector<game::Item> texts, buttons;
    bool named = false;
    for (const game::Item& item : game::items(surface.widget)) {
      if (item.widget == next || item.widget == close) continue;
      if (item.button) buttons.push_back(item);
      else if (!named) named = true;   // the name: the screen's
      else texts.push_back(item);
    }
    const std::string prefix = "tutorial/" + screen_name() + "/";   // each step is new rows
    b.begin_stop("lesson");
    for (const game::Item& item : texts)
      if (!item.label.empty()) b.add_item(ItemNodes::id(item, prefix), nodes_.node(surface, item, item.label));
    add(b, surface, game::describe(next, game::path(surface.widget, next)), prefix);
    for (const game::Item& item : buttons) add(b, surface, item, prefix);
    if (close) add(b, surface, game::describe(close, game::path(surface.widget, close)), prefix);
  }

 private:
  void add(core::GraphBuilder& b, const game::Surface& s, const game::Item& item, const std::string& prefix) {
    const std::string label = nodes_.label(item, current_frame());
    if (!label.empty()) b.add_item(ItemNodes::id(item, prefix), nodes_.node(s, item, label));
  }
  ItemNodes nodes_{*this};
};

}  // namespace

void register_tutorial(core::ScreenManager& screens) { screens.register_screen(std::make_unique<TutorialScreen>()); }

}  // namespace ck3::app
