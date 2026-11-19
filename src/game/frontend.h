#pragma once
// The game's front end as the game itself keeps it, behind its windows: what a widget cannot say. Read through the
// game binding (game/binding.h); nothing is called. Game thread only.
#include <optional>
#include <string>

struct Services;

namespace ck3::game::frontend {

bool init(const Services* sv);
// Whether the front end's list of saves has been read (CFrontEndLoadView::CanDoContinue's first half). The main
// menu offers "Continue, disabled, No Save Game found" while it is not, which is not true yet. Empty when it
// cannot be known: not in the front end, or the binding lacks the members on this platform.
std::optional<bool> saves_listed();

}  // namespace ck3::game::frontend
