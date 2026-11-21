#pragma once
// Rows read from the in-game HUD, shared by the hub (hub.cpp) and the mod's screens that show the same rows on their
// own (Ctrl+R Resources, Ctrl+W In progress). Nothing here is a fixed list: what the game shows for this ruler's
// government, DLC and mods is what is read (docs/design-notes.md, "The in-game hub").
#include <functional>
#include <string>

#include "app/item_nodes.h"
#include "app/modelled_screen.h"
#include "core/graph_builder.h"
#include "game/scan.h"

namespace ck3::app::hud_rows {

// What a screen does to each row's node before it is added (a mod screen closes itself after a row's Enter).
using Wrap = std::function<core::NodeVtablePtr(core::NodeVtablePtr)>;

// CALLS THE ENGINE (game/text.h): an expression of the game's text engine, or a localization key, as the game makes
// it, cleaned ("[GetPlayer.GetAge]" -> "40", "COUNCIL_BUTTON" -> "Council"). Kept for a second: it takes the
// game-state lock, and screens are built every frame.
std::string engine(const std::string& expression);
// One of the HUD's parts by layer and name ("hud_layer", "ingame_topbar"), if it is showing. The checked form,
// during a build, says to `parts` when the HUD has no such part at all (Parts::surface); the other is for a key's
// action, found again when pressed.
game::Surface part(const char* layer, const char* name);
game::Surface part(const char* layer, const char* name, Parts& parts);
// The resources the top bar shows ("Gold, 122, +1.9"), in its order. Enter does the game's click where the
// resource is a button; Space opens its tooltip (the breakdown). False when the top bar is not there.
bool add_resources(core::GraphBuilder& b, ItemNodes& nodes, Parts& parts, const std::string& prefix, const Wrap& wrap = {});
// The things in progress the bottom bar shows (wars with their war score, schemes, raids, situations ...), one row
// each, Enter opens it; a line saying there is nothing when there is nothing.
void add_in_progress(core::GraphBuilder& b, ItemNodes& nodes, Parts& parts, const std::string& prefix, const Wrap& wrap = {});
// A row for a widget whose words are in its tooltip and the texts under it (a resource, the stress bar): named by
// `concept`'s game concept when the game has one, else by its tooltip's first line up to a colon.
void add_tip_row(core::GraphBuilder& b, ItemNodes& nodes, const game::Surface& surface, game::Widget w,
                 const std::string& prefix, const Wrap& wrap = {});

}  // namespace ck3::app::hud_rows
