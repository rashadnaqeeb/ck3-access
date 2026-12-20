#pragma once
// The game's own objects behind its windows: the views its interface handlers keep (the in-game handler's by
// EIngameView, the front end's), each holding the root widget of its .gui file. A screen that knows its window by
// its view cannot be fooled by a name: a mod can move a window to another layer, or give another window its name
// (renaming one the game's code makes by name only stops the game making it), but not change what the game made it
// from (the user, 2026-12-01: "how the mod knows what screen it's on, as hardened as possible"). Read through the game binding (game/binding.h); nothing is called. Game thread only.
#include <optional>
#include <string_view>
#include <vector>

#include "game/gui.h"

struct Services;

namespace ck3::game::views {

bool init(const Services* sv);
// The windows of a view, in the interface that is up (a game's or the front end's): `id` is a view's class
// ("CCharacterWindow", "CFrontEndMainView": one of the handlers' own lists), or a window the game keeps elsewhere,
// found through the objects that hold it, each checked by its class where it has one: "settings" (the main view's
// or the in-game menu's), "game_rules", "encyclopedia", "achievements" (the interface application's), "join_game"
// (the multiplayer view's server browser), "lobby", "account" (the login view), "events" (every event window
// open: the in-game pop-up handler's), "dialogs" (every small dialog open, CGameDialog: the pop-up handler's, in a
// game or the front end). Empty when it has none now; nullopt when it cannot be known: this build's
// binding does not know the way, an object on it is not of its class, or that interface is not up.
std::optional<std::vector<Widget>> windows(std::string_view id);
// Every in-game view class this build's binding knows (for `core views all`).
std::vector<std::string_view> ingame_classes();
// The first of them, or null for none.
std::optional<Widget> window(std::string_view id);
// Whether the character window shows all of a character's traits (its "Click to expand"), not the first five; nullopt
// when it cannot be known.
std::optional<bool> character_traits_expanded();

}  // namespace ck3::game::views
