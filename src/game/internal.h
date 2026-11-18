#pragma once
// Shared between the files of src/game that read the game's memory. Nothing outside src/game includes this.
#include <string>

struct Services;

namespace ck3::game::internal {

// What the loader gave the core (set by game::init); null before it.
const Services* services();

}  // namespace ck3::game::internal
