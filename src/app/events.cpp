// The game's events (the windows of layer `events`: letters, character events, full-screen events...), one model for
// all of them, since they share their parts' names (game/gui/event_windows/): the text first (the title, the
// description and whatever the window adds, the characters and coats of arms in it as rows whose Enter opens
// them), then the options (`option_grid`). The number keys 1 to 9 move to that option and do not pick it (the user,
// 2026-11-20, as in wotr-access); Enter picks. The game's debug tools (`debug_stuff`, in debug mode) are left out.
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

// "-12", "+5", "40": a text that is only a number.
bool is_number(const std::string& s) {
  std::size_t i = (!s.empty() && (s[0] == '-' || s[0] == '+')) ? 1 : 0;
  if (s.rfind("\xE2\x88\x92", 0) == 0) i = 3;   // U+2212, the minus sign the game writes
  if (i >= s.size()) return false;
  for (; i < s.size(); i++)
    if (!(s[i] >= '0' && s[i] <= '9') && s[i] != '.') return false;
  return true;
}

class EventScreen;
EventScreen* g_focused = nullptr;   // the event screen that has focus now, for the number keys

class EventScreen : public ModelledScreen {
 public:
  explicit EventScreen(const char* window) : ModelledScreen(std::string("event:") + window, "events", window) {}
  // The event's title when it has one (a letter has none: its first line says who it is to).
  std::string screen_name() const override {
    const game::Surface s = surface_now();
    const Widget title = game::is_widget(s.widget) ? game::find(s.widget, "title") : nullptr;
    return title && game::is_text(title) ? game::speakable(game::raw_text(title)) : std::string();
  }
  std::vector<core::InputCategory> input_categories() const override {
    return {core::InputCategory::UI, core::InputCategory::Windows};
  }
  bool allows_typeahead() const override { return false; }   // the number keys are the options'
  core::Key initial_focus_stop() const override { return core::Key("event"); }
  void on_focus() override { g_focused = this; ModelledScreen::on_focus(); }
  void on_unfocus() override { if (g_focused == this) g_focused = nullptr; }
  void on_pop() override { if (g_focused == this) g_focused = nullptr; }

  // The number key n: focus goes to option n, read as any move is.
  void go_to_option(int n) {
    if (n >= 1 && n <= static_cast<int>(options_.size())) focus_row(options_[static_cast<std::size_t>(n - 1)]);
  }

 protected:
  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    const Widget grid = need(surface.widget, "option_grid");
    if (!grid) return;
    const Widget debug = game::find_any(surface.widget, "debug_stuff");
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
      const bool portrait = game::first_where_any(text[i].widget, [](Widget w) {
        return game::class_name(w) == "CGuiPortraitButton";
      }) != nullptr;
      if (portrait || is_number(label)) {
        // (a portrait's tooltip begins with the opinion, "-12", and names the character after it)
        std::string who;
        for (const std::string& line : nodes_.tip_lines(text[i].key, text[i].widget, current_frame()))
          if (!is_number(line)) { who = line; break; }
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
  ItemNodes nodes_{*this};
  std::vector<core::ControlId> options_;
};

}  // namespace

void register_events(core::ScreenManager& screens) {
  for (const char* w : kEventWindows) screens.register_screen(std::make_unique<EventScreen>(w));
}

void register_event_keys(core::InputManager& m) {
  for (int n = 1; n <= 9; n++)
    m.register_action("event.option_" + std::to_string(n), {}, core::InputCategory::Windows, [n] {
      if (g_focused) g_focused->go_to_option(n);
    }).bind(keys::Digit1 + n - 1);
}

}  // namespace ck3::app
