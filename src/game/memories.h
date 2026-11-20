#pragma once
// The memories window's own state, read from the game's CMemoriesWindow (docs/game-facts.md, "Memories"). Reads only.
// Game thread only.
#include <optional>

namespace ck3::game::memories {

// Whether the list is newest first (the game's "descending" order); nothing outside a game or when this build's
// binding cannot say.
std::optional<bool> newest_first();

}  // namespace ck3::game::memories
