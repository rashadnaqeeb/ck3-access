#pragma once
// Which build of the game this is, and whether the mod knows it.
//
// Everything in src/game that reads the game's memory was read out of one exact program file. A game patch moves
// every address and may move any member; Steam installs patches unasked, overnight. So the first thing the mod
// does, every start, is write the build it finds itself in at the top of its log, and compare it with the builds
// its layouts were verified on. An unknown build means the mod is OFF, with one spoken line saying so
// (CLAUDE.md, "Rules"): reading a moved member would be speaking nonsense or crashing the game.
//
// After a game patch: `uv run tools/gamepath.py`, `sym.py dump`, `disasm_all.py`, `tools/bindings.py`, re-verify
// the layout tables (docs/platforms.md), then add the new build to the table in the .cpp.
#include <string>

namespace ck3::game::build {

struct Info {
  std::string id;               // what identifies the program file itself: on the Mac, its Mach-O UUID
  std::string version;          // as the launcher shows it: "1.21.0 (Florin)"; empty when the file is not found
  std::string titus_rev;        // the game's source revision, shipped beside it; the same on every platform
  std::string clausewitz_rev;   // the engine's
  std::string folder;           // the game's folder
};

// Reads it from the running process and the files beside the program. Cheap; call it at start.
Info read();
// The name of the verified build this is, or null: the mod must not touch the game.
const char* verified(const Info& info);
// One line for the log.
std::string describe(const Info& info);

}  // namespace ck3::game::build
