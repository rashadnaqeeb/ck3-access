// The game's events (the windows of layer `events`: letters, character events, full-screen events...), one model for
// all of them, since they share their parts' names (game/gui/event_windows/): the text first (the title, the
// description and whatever the window adds, the characters and coats of arms in it as rows whose Enter opens
// them), then the options (`option_grid`). The number keys 1 to 9 move to that option and do not pick it (the user,
// 2026-11-20, as in wotr-access); Enter picks. The game's debug tools (`debug_stuff`, in debug mode) are left out.
#include "core/game_text.h"
#include "app/app.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "core/loc.h"
#include "core/message_builder.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace keys = game::keys;

// Every event window of the game's (each file's window name).
constexpr const char* kEventWindows[] = {
    "character_event",      "letter_event",           "anonymous_letter_event", "fullscreen_event",
    "duel_event",           "big_event_window",       "scheme_preparations_event", "scheme_successful_event",
    "scheme_failed_event",  "scheme_conclusion_event_no_header", "visit_settlement_window",
};

// The number keys' actions: "event.option_1" to "event.option_9", answered by the event screen that has focus.
std::string option_action(int n) { return "event.option_" + std::to_string(n); }

class EventScreen : public ModelledScreen {
 public:
  // Known by the game's own list of the event windows open, whatever their layer: this window by its name.
  explicit EventScreen(const char* window)
      : ModelledScreen(std::string("event:") + window, "events", window), window_(window) {
    known_by({"events"});
  }
  // The event's title when it has one (a letter has none: its first line says who it is to).
  std::string screen_name() const override {
    const game::Surface s = surface_now();
    const Widget title = game::is_widget(s.widget) ? game::find(s.widget, "title") : nullptr;   // lint: any (a name only)
    return title && game::is_text(title) ? game::speakable(game::raw_text(title)) : std::string();
  }
  std::vector<core::InputCategory> input_categories() const override {
    return {core::InputCategory::UI, core::InputCategory::Windows};
  }
  bool allows_typeahead() const override { return false; }   // the number keys are the options'
  core::Key initial_focus_stop() const override { return core::Key("event"); }
  std::vector<core::ScreenAction> actions() override {
    std::vector<core::ScreenAction> out = ModelledScreen::actions();
    for (int n = 1; n <= 9; n++) out.push_back({option_action(n), [this, n] { go_to_option(n); }});
    return out;
  }

  // The number key n: focus goes to option n, read as any move is.
  void go_to_option(int n) {
    if (n >= 1 && n <= static_cast<int>(options_.size())) focus_row(options_[static_cast<std::size_t>(n - 1)]);
  }

 protected:
  bool accepts(const game::Surface& s) const override { return s.name == window_; }
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget grid = need(surface.widget, "option_grid");
    if (!grid) return;
    const Widget debug = optional_part(surface.widget, "debug_stuff");   // the debug mode's own buttons: only in debug mode
    b.note_reference(debug);   // left out on purpose
    std::vector<game::Item> text, options;
    const std::vector<game::Item> items = game::items(surface.widget);
    for (std::size_t i = 0; i < items.size(); i++) {
      const game::Item& item = items[i];
      if (debug && game::is_under(item.widget, debug)) continue;
      if (game::is_under(item.widget, grid)) { if (item.button) options.push_back(item); }
      else text.push_back(item);
    }
    // Wait for the options: an event fades in with its text before its buttons are filled in.
    if (options.empty()) return waiting("the event's options");
    b.begin_stop("event");
    for (std::size_t i = 0; i < text.size(); i++) {
      std::string label = nodes_.label(text, i, current_frame());
      if (label.empty() || captions::is_caption(text, i)) continue;
      // A portrait (or the button around one) says nothing of its own but its opinion of you, and an opinion text
      // only its number: both are named by their tooltip's first line (the character; "...'s Opinion of you").
      const bool portrait = game::first_where_any(text[i].widget, [](Widget w) { return game::is_portrait(w); }) != nullptr;
      if (portrait || core::is_number(label)) {
        // (a portrait's tooltip begins with the opinion, "-12", and names the character after it)
        std::string who;
        for (const std::string& line : nodes_.tip_lines(text[i].key, text[i].widget, current_frame()))
          if (!core::is_number(line)) { who = line; break; }
        if (!who.empty() && who.find(label) == std::string::npos) {
          core::MessageBuilder m;
          m.list_item().fragment(captions::without_colon(who));
          if (!text[i].label.empty()) m.list_item().fragment(text[i].label);
          label = m.build();
        }
      }
      b.add_item(ItemNodes::id(text[i], key_prefix()), nodes_.node(surface, text[i], label));
    }
    b.begin_stop("options").push_context(loc::text("event.options"));
    options_.clear();
    for (const game::Item& option : options) {
      const std::string label = nodes_.label(option, current_frame());
      if (label.empty()) continue;
      const core::ControlId id = ItemNodes::id(option, key_prefix());
      options_.push_back(id);
      b.add_item(id, nodes_.node(surface, option, label));
    }
    b.pop_context();
  }

 private:
  std::string key_prefix() const { return std::string(key()) + "/"; }
  std::string window_;
  ItemNodes nodes_{*this};
  std::vector<core::ControlId> options_;
};

}  // namespace

// Any other event window (a mod's own kind of event, or one of these renamed): known by the game's own list of the
// event windows open (game/views.h, "events"), whatever its name, and read with the same model.
class OtherEventScreen : public EventScreen {
 public:
  OtherEventScreen() : EventScreen("") {}

 protected:
  bool accepts(const game::Surface& s) const override {
    for (const char* w : kEventWindows)
      if (s.name == w) return false;   // one of the screens above has it
    return true;
  }
};

void register_events(core::ScreenManager& screens) {
  for (const char* w : kEventWindows) screens.register_screen(std::make_unique<EventScreen>(w));
  screens.register_screen(std::make_unique<OtherEventScreen>());
}

void register_event_keys(core::InputManager& m) {
  for (int n = 1; n <= 9; n++)
    m.register_action(option_action(n), loc::Message::localized("ui", "action.event.option", {{"n", loc::Message::number(n)}}),
                      core::InputCategory::Windows, [n] { act_on_current(option_action(n)); })
        .bind(keys::Digit1 + n - 1);
}

}  // namespace ck3::app
