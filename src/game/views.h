#pragma once
// The game's own objects behind its windows: the views its interface handlers keep (the in-game handler's by
// EIngameView, the front end's), each holding the root widget of its .gui file. A screen that knows its window by
// its view cannot be fooled by a name: a mod can rename a window, or give another window its name, but not change
// what the game made it from (the user, 2026-12-01: "how the mod knows what screen it's on, as hardened as
// possible"). Read through the game binding (game/binding.h); nothing is called. Game thread only.
#include <optional>
#include <string_view>

#include "game/gui.h"

struct Services;

namespace ck3::game::views {

bool init(const Services* sv);
// The window of the view of class `cls` ("CCharacterWindow", "CFrontEndMainView"), in the interface that is up (a
// game's or the front end's). Null when the view has no window now (not built yet). nullopt when it cannot be known:
// this build's binding does not know the view, the object there is not of that class, or that interface is not up.
std::optional<Widget> window(std::string_view cls);
// Whether the character window shows all of a character's traits (its "Click to expand"), not the first five; nullopt
// when it cannot be known.
std::optional<bool> character_traits_expanded();

}  // namespace ck3::game::views
