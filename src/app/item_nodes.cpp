#include "app/item_nodes.h"

#include "app/speech.h"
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

}  // namespace

std::string ItemNodes::label(const game::Item& item, int frame) {
  if (!item.label.empty()) return item.label;
  auto it = tip_labels_.find(item.key);
  if (it == tip_labels_.end() || frame - it->second.frame > 120) {
    const core::GameText tip = core::clean_game_text(game::tooltip(item.widget));
    it = tip_labels_.insert_or_assign(item.key, TipLabel{tip.lines.empty() ? std::string() : tip.lines[0].text, frame}).first;
  }
  return it->second.label;
}

core::NodeVtablePtr ItemNodes::node(const game::Item& item, const std::string& label) {
  const game::Widget w = item.widget;
  core::Screen* screen = &screen_;
  auto open_tooltip = [screen, w] {
    if (auto doc = tooltip_doc(w)) core::TooltipScreen::open(*screen, std::move(*doc));
    else speech::speak(loc::text("nav.no_tooltip"), false);
  };
  if (!item.button) return core::controls::text([label] { return label; }, open_tooltip);
  const std::string spoken = label.empty() ? loc::text("fallback.unlabelled") : label;
  const bool enabled = !item.disabled;
  auto vt = core::controls::button(
      [spoken] { return spoken; },
      [w] { if (game::is_widget(w) && game::is_button(w) && !game::disabled(w)) game::click(w); },
      [enabled] { return enabled; });
  vt->on_tooltip = open_tooltip;
  return vt;
}

}  // namespace ck3::app
