#include "app/text_entry.h"

#include <memory>

#include "app/speech.h"
#include "core/loc.h"
#include "core/text_entry.h"
#include "game/keys.h"

namespace ck3::app::text_entry {
namespace {

namespace keys = game::keys;

class TextEntryScreen : public core::Screen {
 public:
  TextEntryScreen(std::string layer, std::string surface, std::string key, std::string label)
      : layer_(std::move(layer)), surface_(std::move(surface)), key_(std::move(key)), label_(std::move(label)) {}
  std::string_view key() const override { return "overlay.text_entry"; }
  bool is_active() override { return false; }   // only ever a child screen
  // The navigation stands down: every key but the three that end the typing belongs to the field.
  bool captures_raw_input() const override { return true; }
  bool allows_typeahead() const override { return false; }

  void on_push() override {
    const game::Widget w = field();
    if (!w) return;
    game::focus(w);
    keys::set_text_entry(true);
    last_ = game::raw_text(w);
    caret_ = game::edit_caret(w);
  }
  void on_focus() override {
    if (!speak_) return;
    speak_(loc::text("edit.begin", {{"label", label_}, {"value", last_.empty() ? loc::text("value.blank") : last_}}));
  }
  void on_pop() override {
    keys::set_text_entry(false);
    const game::Widget w = field();
    if (w && game::focused() == w) game::unfocus();   // the field's editing-finished callbacks run
  }

  void on_update() override {
    frames_++;
    const game::Widget w = field();
    if (!w) { close(); return; }
    // Say what the last keys did: the text that came or went, or where the caret now stands.
    const std::string now = game::raw_text(w);
    const int caret = game::edit_caret(w);
    if (now != last_) speech::speak(core::text_entry::change(last_, now), true);
    else if (caret != caret_) speech::speak(core::text_entry::at_caret(now, caret), true);
    last_ = now;
    caret_ = caret;

    if (ending_ > 0) {   // Enter was given to the field: let it act on it, then step out
      if (--ending_ == 0) close();
      return;
    }
    const core::KeySource& k = keys::source();
    if (k.just_pressed(keys::Escape) || k.just_pressed(keys::Tab)) { close(); return; }
    if (k.just_pressed(keys::Return) || k.just_pressed(keys::KeypadEnter)) {
      keys::pass_to_game(keys::Return);
      ending_ = 3;
      return;
    }
    if (frames_ > 3 && game::focused() != w) close();   // the game took the focus away: the typing is over
  }

 private:
  // The field, found again by its path every frame: a widget pointer is never kept.
  game::Widget field() const {
    const game::Surface s = game::find_surface(layer_, surface_);
    if (!game::is_widget(s.widget)) return nullptr;
    const game::Widget w = game::resolve(s.widget, key_);
    return w && game::is_editbox(w) && !game::hidden(w) ? w : nullptr;
  }
  void close() {
    if (core::Screen* p = parent()) p->remove_child();   // retired, not destroyed, until the next tick
  }

  std::string layer_, surface_, key_, label_, last_;
  int caret_ = 0, frames_ = 0, ending_ = 0;
};

}  // namespace

void begin(core::Screen& screen, const game::Surface& surface, std::string key, std::string label) {
  screen.deepest()->push_child(
      std::make_unique<TextEntryScreen>(surface.layer, surface.name, std::move(key), std::move(label)));
}

void reset() { keys::set_text_entry(false); }

}  // namespace ck3::app::text_entry
