#pragma once
// Turns the rows the scan reads (game/scan.h) into graph nodes, the same way for every screen built from them: a
// button is a button that clicks through the game's own handler, a text is a text line, both open the widget's
// tooltip in the tooltip reader on Space, and a button with no text of its own is named from its tooltip.
#include <string>
#include <unordered_map>
#include "core/graph_types.h"
#include "core/screen.h"
#include "game/scan.h"

namespace ck3::app {

class ItemNodes {
 public:
  explicit ItemNodes(core::Screen& screen) : screen_(screen) {}
  // The row's label: its own text, else the first line of its tooltip, else empty (a picture with nothing to say).
  // Asking for a tooltip calls into the engine, so that answer is kept for two seconds, not asked on every render.
  std::string label(const game::Item& item, int frame);
  // The node for a row. Closures hold VALUES read now (a render may be watched for several frames after the widget
  // is gone); the widget pointer is held only by the actions, which the key graph runs straight after a fresh
  // render and which check the pointer again before use.
  core::NodeVtablePtr node(const game::Item& item, const std::string& label);
  // The identity of a row: the widget, then its path under `prefix`.
  static core::ControlId id(const game::Item& item, const std::string& prefix) {
    return core::ControlId::referenced(item.widget, core::Key(prefix + item.key));
  }

 private:
  struct TipLabel { std::string label; int frame; };
  core::Screen& screen_;
  std::unordered_map<std::string, TipLabel> tip_labels_;
};

}  // namespace ck3::app
