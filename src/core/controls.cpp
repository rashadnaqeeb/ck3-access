#include "core/controls.h"

#include "core/graph_announcer.h"
#include "core/loc.h"

namespace ck3::core::controls {
namespace {

const std::vector<std::string> kStandardOrder = {
    std::string(announcement_kinds::kLabel),    std::string(announcement_kinds::kRole),
    std::string(announcement_kinds::kValue),    std::string(announcement_kinds::kSelected),
    std::string(announcement_kinds::kEnabled),  std::string(announcement_kinds::kPosition),
    std::string(announcement_kinds::kTooltip),
};

ControlType typed(std::string key, const char* role_key) {
  ControlType t;
  t.key = std::move(key);
  t.order = kStandardOrder;
  if (role_key != nullptr) {
    t.common = [role_key] {
      return std::vector<NodeAnnouncement>{
          NodeAnnouncement([role_key] { return loc::text(role_key); }, false, announcement_kinds::kRole)};
    };
  }
  return t;
}

bool on(const Flag& f, bool when_unset) { return f ? f() : when_unset; }

}  // namespace

namespace types {
const ControlType button = typed("button", "role.button");
const ControlType toggle = typed("toggle", "role.toggle");
const ControlType slider = typed("slider", "role.slider");
const ControlType radio_button = typed("radio_button", "role.radio_button");
const ControlType combo_box = typed("combo_box", "role.combo_box");
const ControlType tab = typed("tab", "role.tab");
const ControlType edit = typed("edit", "role.edit");
const ControlType key_binding = typed("key_binding", "role.key_binding");
const ControlType group = typed("group", nullptr);
const ControlType text = typed("text", nullptr);
const std::vector<const ControlType*>& all() {
  static const std::vector<const ControlType*> list = {&button, &toggle, &slider, &radio_button,
                                                       &combo_box, &tab, &edit, &key_binding, &group, &text};
  return list;
}
}  // namespace types

NodeAnnouncement position(int index, int count) {
  return NodeAnnouncement(
      [index, count] {
        return loc::text("nav.position", {{"index", std::to_string(index)}, {"count", std::to_string(count)}});
      },
      false, announcement_kinds::kPosition);
}

NodeAnnouncement label_part(Text label) { return NodeAnnouncement(std::move(label), false, announcement_kinds::kLabel); }

NodeAnnouncement disabled_part(Flag enabled) {
  return NodeAnnouncement([enabled] { return on(enabled, true) ? std::string() : loc::text("state.disabled"); }, true,
                          announcement_kinds::kEnabled);
}

NodeAnnouncement selected_part(Flag selected) {
  return NodeAnnouncement([selected] { return on(selected, false) ? loc::text("state.selected") : std::string(); }, true,
                          announcement_kinds::kSelected);
}

NodeAnnouncement tooltip_part(Text description) {
  return NodeAnnouncement(std::move(description), false, announcement_kinds::kTooltip);
}

NodeVtablePtr heading(Text text) {
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &types::text;
  v->announcements = {label_part(text),
                      NodeAnnouncement([] { return loc::text("role.heading"); }, false, announcement_kinds::kRole)};
  v->search_text = text;
  return v;
}

NodeVtablePtr text(Text text, Action tooltip) {
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &types::text;
  v->announcements = {label_part(std::move(text))};
  v->on_tooltip = std::move(tooltip);
  return v;
}

NodeVtablePtr button(Text label, Action activate, Flag enabled, std::optional<NodeAnnouncement> pos) {
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &types::button;
  v->announcements = {label_part(label), disabled_part(enabled)};
  if (pos) v->announcements.push_back(std::move(*pos));
  v->search_text = label;
  v->on_activate = [enabled, activate] {
    if (!on(enabled, true)) return;
    if (activate) activate();
  };
  return v;
}

NodeVtablePtr toggle(Text label, Flag checked, Action on_toggle, Flag enabled, std::optional<NodeAnnouncement> pos,
                     bool announce_on_activate) {
  Text value = [checked] { return loc::text(on(checked, false) ? "value.on" : "value.off"); };
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &types::toggle;
  // The value is always LIVE: a flip the game makes under focus announces itself. Safe beside the synchronous
  // state_text, because the navigator rebaselines the live watch after speaking it.
  v->announcements = {label_part(label), NodeAnnouncement(value, true, announcement_kinds::kValue), disabled_part(enabled)};
  if (pos) v->announcements.push_back(std::move(*pos));
  v->search_text = label;
  if (announce_on_activate) v->state_text = value;
  v->on_activate = [enabled, on_toggle] {
    if (!on(enabled, true)) return;
    if (on_toggle) on_toggle();
  };
  return v;
}

NodeVtablePtr choice_option(Text label, Flag selected, Action select, std::optional<NodeAnnouncement> pos) {
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &types::radio_button;
  v->announcements = {label_part(label), selected_part(std::move(selected))};
  if (pos) v->announcements.push_back(std::move(*pos));
  v->search_text = label;
  v->on_activate = [select] { if (select) select(); };
  return v;
}

NodeVtablePtr slider(Text label, Text value, std::function<void(int, bool)> adjust, Flag enabled, Text description,
                     Action tooltip, std::optional<NodeAnnouncement> pos, bool value_settles_later) {
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &types::slider;
  NodeAnnouncement value_part(value, value_settles_later, announcement_kinds::kValue);
  value_part.urgent = value_settles_later;
  v->announcements = {label_part(label), std::move(value_part), disabled_part(enabled)};
  if (description) v->announcements.push_back(tooltip_part(std::move(description)));
  if (pos) v->announcements.push_back(std::move(*pos));
  v->search_text = label;
  if (!value_settles_later) v->state_text = value;  // spoken, interrupting, after each step: friendly to a held key
  v->on_adjust = [enabled, adjust](int sign, bool large) {
    if (!on(enabled, true)) return;
    if (adjust) adjust(sign, large);
  };
  v->on_tooltip = std::move(tooltip);
  return v;
}

NodeVtablePtr group(Text label) {
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &types::group;
  v->announcements = {label_part(label)};
  v->search_text = label;
  return v;
}

NodeVtablePtr dropdown(Text label, Text value, Action open_list, Flag enabled, Text description, Action tooltip,
                       std::optional<NodeAnnouncement> pos) {
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &types::combo_box;
  // LIVE value: coming back from the list with a new pick announces it.
  v->announcements = {label_part(label), NodeAnnouncement(std::move(value), true, announcement_kinds::kValue),
                      disabled_part(enabled)};
  if (description) v->announcements.push_back(tooltip_part(std::move(description)));
  if (pos) v->announcements.push_back(std::move(*pos));
  v->search_text = label;
  v->on_activate = [enabled, open_list] {
    if (!on(enabled, true)) return;
    if (open_list) open_list();
  };
  v->on_tooltip = std::move(tooltip);
  return v;
}

NodeVtablePtr key_binding(Text label, Text keys, Action change, Action more) {
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &types::key_binding;
  v->announcements = {label_part(label), NodeAnnouncement(std::move(keys), true, announcement_kinds::kValue)};
  v->search_text = label;
  v->on_activate = std::move(change);
  v->on_secondary = std::move(more);
  return v;
}

NodeVtablePtr tab(Text label, Flag selected, Action select, bool announce_on_activate) {
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &types::tab;
  v->announcements = {label_part(label), selected_part(selected)};
  v->search_text = label;
  if (announce_on_activate)
    v->state_text = [selected] { return on(selected, false) ? loc::text("state.selected") : std::string(); };
  v->on_activate = [select] { if (select) select(); };
  return v;
}

NodeVtablePtr text_field(Text label, Text value, Action edit, Flag enabled, Action tooltip) {
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &types::edit;
  v->announcements = {label_part(label),
                      NodeAnnouncement(
                          [value] {
                            std::string now = value ? value() : std::string();
                            return now.empty() ? loc::text("value.blank") : now;
                          },
                          true, announcement_kinds::kValue),
                      disabled_part(enabled)};
  v->search_text = label;
  v->on_activate = [enabled, edit] {
    if (!on(enabled, true)) return;
    if (edit) edit();
  };
  v->on_tooltip = std::move(tooltip);
  return v;
}

void install_announcer_wording() {
  GraphAnnouncer::position_text = [](int index, int count) {
    return loc::text("nav.position", {{"index", std::to_string(index)}, {"count", std::to_string(count)}});
  };
  GraphAnnouncer::expanded_state_text = [](bool expanded) {
    return loc::text(expanded ? "value.expanded" : "value.collapsed");
  };
}

}  // namespace ck3::core::controls
