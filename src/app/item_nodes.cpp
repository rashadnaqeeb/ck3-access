#include "app/item_nodes.h"

#include <algorithm>
#include <cmath>

#include "app/dropdown_list.h"
#include "app/speech.h"
#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/loc.h"
#include "core/overlay_screens.h"

namespace ck3::app {
namespace {

// The tooltip of a widget as a document, or null when it has none. Links (the words that have a tooltip of their
// own) are not followable yet: how to ask the game for a concept's tooltip is still to be found.
std::shared_ptr<core::TooltipDoc> tooltip_doc(game::Widget w) {
  if (!game::is_widget(w)) return nullptr;
  const core::GameText text = core::clean_game_text(game::tooltip(w));
  if (text.lines.empty()) return nullptr;
  auto doc = std::make_shared<core::TooltipDoc>();
  for (std::size_t i = 0; i < text.lines.size(); i++) {
    core::TooltipRow row;
    row.text = text.lines[i].text;
    row.heading_level = text.lines[i].heading_level;
    row.header = i == 0 && row.heading_level != 0;
    doc->rows.push_back(std::move(row));
  }
  return doc;
}

// One step of a slider: the game's own step, or a twentieth of the range when it names none.
void step_slider(game::Widget w, int sign) {
  if (!game::is_widget(w) || !game::is_slider(w) || game::disabled(w)) return;
  const game::SliderRange r = game::slider(w);
  const float step = r.step > 0 ? r.step : (r.max - r.min) / 20;
  game::set_slider(w, std::clamp(r.value + static_cast<float>(sign) * step, std::min(r.min, r.max), std::max(r.min, r.max)));
}

}  // namespace

void ItemNodes::open_tooltip(core::Screen& screen, game::Widget w) {
  if (auto doc = tooltip_doc(w)) core::TooltipScreen::open(screen, std::move(*doc));
  else speech::speak(loc::text("nav.no_tooltip"), false);
}

std::string ItemNodes::tip_line(const std::string& key, game::Widget w, int frame) {
  auto it = tip_labels_.find(key);
  if (it == tip_labels_.end() || frame - it->second.frame > 120) {
    const core::GameText tip = core::clean_game_text(game::tooltip(w));
    it = tip_labels_.insert_or_assign(key, TipLabel{tip.lines.empty() ? std::string() : tip.lines[0].text, frame}).first;
  }
  return it->second.label;
}

std::string ItemNodes::label(const game::Item& item, int frame) {
  if (!item.label.empty()) return item.label;
  return tip_line(item.key, item.widget, frame);
}

core::NodeVtablePtr ItemNodes::node(const game::Surface& surface, const game::Item& item, const std::string& label,
                                    const RowExtras& extras) {
  namespace controls = core::controls;
  const game::Widget w = item.widget;
  const game::Widget tip_from = extras.tooltip_from ? extras.tooltip_from : w;
  core::Screen* screen = &screen_;
  auto tooltip = [screen, tip_from] { open_tooltip(*screen, tip_from); };
  const std::string spoken = label.empty() && item.button ? loc::text("fallback.unlabelled") : label;
  auto name = [spoken] { return spoken; };
  auto enabled = [w] { return !(game::is_widget(w) && game::disabled(w)); };
  core::NodeVtablePtr vt;

  switch (item.kind) {
    case game::Kind::Text:
      vt = controls::text(name, tooltip);
      break;
    case game::Kind::Button:
      vt = controls::button(name, [w] { if (game::is_widget(w) && game::is_button(w) && !game::disabled(w)) game::click(w); },
                            enabled);
      if (item.selected)
        vt->announcements.push_back(controls::selected_part(
            [w] { return game::is_widget(w) && game::is_button(w) && game::pressed_in(w).value_or(false); }));
      break;
    case game::Kind::Toggle:
      // The game shows a click's effect a frame later: the new value is spoken when it arrives, not guessed.
      vt = controls::toggle(name, [w] { return game::is_widget(w) && game::is_checkbox(w) && game::checked(w); },
                            [w] { if (game::is_widget(w) && game::is_checkbox(w) && !game::disabled(w)) game::click(w); },
                            enabled, {}, false);
      break;
    case game::Kind::Slider: {
      const game::Widget shown = extras.value_text;
      const std::string fallback = item.value;
      auto value = [w, shown, fallback] {
        if (shown && game::is_widget(shown) && game::is_text(shown)) return game::speakable(game::raw_text(shown));
        if (game::is_widget(w) && game::is_slider(w)) return game::describe(w, {}).value;
        return fallback;
      };
      vt = controls::slider(name, value, [w](int sign, bool) { step_slider(w, sign); }, enabled, {}, {}, {}, true);
      break;
    }
    case game::Kind::Dropdown: {
      const game::Surface where{nullptr, surface.layer, surface.name, 0, false};   // the names only, never the widget
      const std::string key = item.key, fallback = item.value;
      auto value = [w, fallback] {
        return game::is_widget(w) && game::is_dropdown(w) ? game::dropdown_value(w) : fallback;
      };
      auto open_list = [screen, where, key, spoken] { dropdown_list::open(*screen, where, key, spoken); };
      vt = controls::dropdown(name, value, open_list, enabled);
      break;
    }
  }
  vt->on_tooltip = tooltip;
  if (!extras.description.empty()) {
    const std::string description = extras.description;
    vt->announcements.push_back(controls::tooltip_part([description] { return description; }));
  }
  return vt;
}

}  // namespace ck3::app
