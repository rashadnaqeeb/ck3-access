#pragma once
// The control library: node factories that assemble a NodeVtable with the spoken conventions every screen shares
// (role words through the role.* locale keys, state.disabled, state.selected, nav.position "n of m"), and the
// control-type registry they stamp. Ported from wotr-access src/UI/GraphNodes.cs and src/UI/ControlTypes.cs; only
// the game-agnostic factories, since a factory that knows a game object belongs with the game code.
//
// Sounds: wotr-access played the game's click inside these closures because it bypassed the view that played it.
// Here activation goes through the game's own click handler, which plays its own sound, so there is none.
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include "core/graph_types.h"

namespace ck3::core::controls {

using Text = std::function<std::string()>;
using Flag = std::function<bool()>;
using Action = std::function<void()>;

// The control types. Each owns its settings key, the speak order of its parts and its role word.
namespace types {
extern const ControlType button, toggle, slider, radio_button, combo_box, tab, edit, key_binding, group, text;
const std::vector<const ControlType*>& all();
}  // namespace types

// ---- announcement parts ----
NodeAnnouncement position(int index, int count);  // "2 of 7"
NodeAnnouncement label_part(Text label);          // always first in the standard order
NodeAnnouncement disabled_part(Flag enabled);     // silent while enabled; LIVE
NodeAnnouncement selected_part(Flag selected);    // "selected" when selected; LIVE
NodeAnnouncement tooltip_part(Text description);  // the description, read last, after the position; a user-togglable kind

// ---- controls ----
// "<text>, heading"
NodeVtablePtr heading(Text text);
// A read-only line, optionally with a tooltip to open on Space.
NodeVtablePtr text(Text text, Action tooltip = {});
// "label, button[, disabled][, n of m]". A disabled button consumes activation silently.
NodeVtablePtr button(Text label, Action activate, Flag enabled = {}, std::optional<NodeAnnouncement> position = {});
// "label, toggle, on/off[, disabled]". The value is LIVE and is also spoken at once after activation; pass
// announce_on_activate false for a toggle whose effect settles later, and let the live watch speak the truth.
NodeVtablePtr toggle(Text label, Flag checked, Action on_toggle, Flag enabled = {},
                     std::optional<NodeAnnouncement> position = {}, bool announce_on_activate = true);
// One option of a single-select group: "label, radio button[, selected][, n of m]".
NodeVtablePtr choice_option(Text label, Flag selected, Action select, std::optional<NodeAnnouncement> position = {});
// "label, slider, value[, disabled][, description]". Left/Right call adjust(sign, large); the value is spoken
// after each step. Pass value_settles_later for a slider whose value text only changes a frame after the step:
// the value is then watched and spoken (interrupting) when it changes, instead of being read at once and stale.
NodeVtablePtr slider(Text label, Text value, std::function<void(int sign, bool large)> adjust, Flag enabled = {},
                     Text description = {}, Action tooltip = {}, std::optional<NodeAnnouncement> position = {},
                     bool value_settles_later = false);
// An expandable group header: label only; the announcer appends expanded / collapsed. Use with begin_group().
NodeVtablePtr group(Text label);
// "label, combo box, current option[, disabled]". Activation opens the option list (ChoiceScreen); deliberately
// not Left/Right, which in a tree mean collapse and ascend.
NodeVtablePtr dropdown(Text label, Text value, Action open_list, Flag enabled = {}, Text description = {},
                       Action tooltip = {}, std::optional<NodeAnnouncement> position = {});
// "label, key binding, keys" (wotr-access's ModBinding): the keys LIVE, so a new key is read when focus comes back.
// Enter `change` (take a new key), Backspace `more` (add a key, clear them).
NodeVtablePtr key_binding(Text label, Text keys, Action change, Action more);
// "label, tab[, selected]". Activation selects it and says "selected". Pass announce_on_activate false for a tab
// whose selected state only follows a frame later: the live watch then says "selected" when it becomes true.
NodeVtablePtr tab(Text label, Flag selected, Action select, bool announce_on_activate = true);

// "label, edit, value[, disabled]", "blank" for an empty one. Activation starts typing into it (the caller's
// `edit`); the value is LIVE, so what was typed is read when typing ends. (wotr-access: CharGenNodes.TextField.)
NodeVtablePtr text_field(Text label, Text value, Action edit, Flag enabled = {}, Action tooltip = {});

// Points the announcer's wording hooks (the automatic "n of m", expanded / collapsed) at the locale. Once, at start.
void install_announcer_wording();

}  // namespace ck3::core::controls
