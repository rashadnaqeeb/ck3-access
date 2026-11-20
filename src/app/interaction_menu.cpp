// A character's interactions (`character_interaction_menu_window` in the `top` layer;
// game/gui/interaction_menu_window.gui, its items in interaction_templates.gui), opened by a portrait's right-click
// (the mod's Backspace on a person).
//
// From the picture (2026-11-20, the player's heir): a header with the character's first name and three small
// buttons (pin, customize, go to location); then the interactions under category headings (Diplomacy, Personal,
// Hostile, Courtier, and the debug mode's own), each an icon and a name, greyed when it cannot be done now; a group
// longer than the game shows ends with "2 more...", which opens the rest beside the menu.
//
// Two Tab-stops: the interactions, where focus starts, each category a heading (a context and a region), each
// interaction a button read with whether it can be done and its tooltip (what it does, or why not); then the
// header's buttons. Enter does the interaction through the game's own button (the item's inner `interaction_button`;
// the outer one is only its hover area). "N more..." opens the rest, read under it, as soon as focus arrives on it
// (the user, 2026-11-20): the game shows one category's rest at a time, beside the menu, so arriving on another
// category's "N more..." closes the one before; Enter on it goes to the first of the rest.
#include <functional>
#include <memory>
#include <optional>

#include "app/app.h"
#include "app/modelled_screen.h"
#include "app/screens.h"
#include "core/graph_builder.h"
#include "core/loc.h"

namespace ck3::app {
namespace {

using game::Widget;

constexpr const char* kLayer = "top";
constexpr const char* kSurface = "character_interaction_menu_window";

void collect_named(Widget w, std::string_view name, std::vector<Widget>& out, int depth = 0) {
  if (depth > 30 || game::hidden(w)) return;
  if (game::name(w) == name) { out.push_back(w); return; }
  for (Widget k : game::children(w)) collect_named(k, name, out, depth + 1);
}

Widget first_text(Widget w) { return game::first_where(w, [](Widget x) { return game::is_text(x); }); }

class InteractionMenuScreen : public ModelledScreen {
 public:
  InteractionMenuScreen() : ModelledScreen("interaction_menu", kLayer, kSurface) {}
  core::Key initial_focus_stop() const override { return core::Key("interactions"); }
  // The window's title is the character's name in its header.
  std::string screen_name() const override {
    const game::Surface s = surface_now();
    if (!s.widget) return {};
    for (const char* n : {"character_name", "character_name_me"})
      if (const Widget t = game::find(s.widget, n); t && game::is_text(t)) return game::speakable(game::raw_text(t));
    return {};
  }

  // Focus on a "N more..." whose rest is not shown: the game's button is pressed, and focus stays on it.
  void on_update() override {
    const std::optional<core::ControlId> focus = focused_row();
    if (!focus) return;
    for (const MoreRow& m : more_rows_) {
      if (m.id != *focus) continue;
      if (opened_more_ != m.key && pressed_more_ != m.key && m.click) {
        pressed_more_ = m.key;
        opened_more_ = m.key;
        land_more_ = false;
        m.click();
      }
      return;
    }
    pressed_more_.clear();   // focus left them: arriving on one again presses it again if its rest is not shown
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    surface_ = surface;
    frame_ = current_frame();
    more_rows_.clear();
    const Widget window = surface.widget;
    const Widget list = need(window, "category_interaction_list");
    if (!list) return;
    const Widget more = game::find(window, "more_interactions_container");   // shown only while open

    b.begin_stop("interactions");
    for (Widget category : game::shown_children(list)) {
      const Widget name = game::find(category, "category_name");
      const std::string title = name ? game::speakable(game::raw_text(name)) : std::string();
      b.set_region(core::Key("im:cat:" + title));
      b.push_context(title);
      std::vector<Widget> items;
      collect_named(category, "interaction_widget", items);
      for (Widget item : items) {
        const bool is_more = add_interaction(b, item);
        // "N more..." pressed: the rest of the category, read under it.
        if (is_more && more && opened_more_ == game::path(window, item)) {
          std::vector<Widget> rest;
          collect_named(more, "interaction_widget", rest);
          bool first = true;
          first_rest_.reset();
          for (Widget r : rest) {
            const std::optional<core::ControlId> id = add_interaction_id(b, r);
            if (first && id) first_rest_ = id;
            if (first && id && land_more_) { focus_row(*id); land_more_ = false; }
            first = false;
          }
        }
      }
      b.pop_context();
    }
    if (!more) { opened_more_.clear(); first_rest_.reset(); }

    // The header's buttons: pin, customize, rename, go to location.
    b.begin_stop("header");
    b.set_region(core::Key());
    if (const Widget info = game::find(window, "character_info"))
      for (const game::Item& it : game::items(info)) {
        if (!it.button) continue;
        game::Item item = it;
        item.key = game::path(window, it.widget);
        const std::string label = nodes_.label(item, frame_);
        if (!label.empty()) b.add_item(ItemNodes::id(item, "im:"), nodes_.node(surface_, item, label));
      }
  }

 private:
  // One interaction: its inner button (the click), named by its text, its tooltip from the outer hover area. True
  // when it is a "N more..." entry (no tooltip of its own).
  bool add_interaction(core::GraphBuilder& b, Widget item) { return add_interaction_id(b, item, true).has_value() && last_more_; }
  std::optional<core::ControlId> add_interaction_id(core::GraphBuilder& b, Widget item, bool track_more = false) {
    last_more_ = false;
    const Widget button = game::find(item, "interaction_button");
    if (!button) return std::nullopt;
    const Widget text = first_text(button);
    const std::string label = text ? game::speakable(game::raw_text(text)) : std::string();
    if (label.empty()) return std::nullopt;
    // the outer button with the tooltip (the item's hover area): the nearest button around the inner one
    Widget hover = nullptr;
    for (Widget p = game::parent(button); p && p != item && !hover; p = game::parent(p))
      if (game::is_button(p)) hover = p;
    game::Item it = game::describe(button, game::path(surface_.widget, item));
    it.kind = game::Kind::Button;
    it.button = true;
    it.disabled = game::disabled(button);
    RowExtras extras;
    extras.tooltip_from = hover ? hover : button;
    core::NodeVtablePtr vt = nodes_.node(surface_, it, label, extras);
    // "N more..." is an entry that is no interaction of its own: no interaction icon (`IsCharacterInteraction`)
    const bool more = game::find(button, "interaction_icon") == nullptr;
    const core::ControlId id = ItemNodes::id(it, "im:");
    if (track_more && more) {
      last_more_ = true;
      const std::string key = game::path(surface_.widget, item);
      auto click = vt->on_activate;   // the game's own press (the node's closure finds the button again)
      more_rows_.push_back(MoreRow{id, key, click});
      // Enter: the first of the rest (open already, as focus arrived), or open it and go there.
      vt->on_activate = [this, key, click] {
        land_more_ = true;
        if (opened_more_ == key && first_rest_) { focus_row(*first_rest_); land_more_ = false; return; }
        opened_more_ = key;
        if (click) click();
      };
    }
    b.add_item(id, vt);
    return id;
  }

  struct MoreRow {
    core::ControlId id;
    std::string key;
    std::function<void()> click;
  };
  std::vector<MoreRow> more_rows_;            // this render's "N more..." rows
  std::string pressed_more_;                  // the one pressed as focus arrived, while focus stays on it
  std::optional<core::ControlId> first_rest_; // the first of the rest shown
  ItemNodes nodes_{*this};
  game::Surface surface_;
  int frame_ = 0;
  bool last_more_ = false;
  std::string opened_more_;   // the "N more..." entry pressed, while the rest shows
  bool land_more_ = false;    // focus goes to the first of the rest when it shows
};

}  // namespace

void register_interaction_menu(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<InteractionMenuScreen>());
}

}  // namespace ck3::app
