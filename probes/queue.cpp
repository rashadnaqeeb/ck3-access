// One console command put in the console's queue, as the game's own debug windows do (CDebugTutorialWindow::
// ToggleTutorialEnabled), for the game to run on its next in-game update (CIngameInterfaceIdlerGfx::
// UpdateWithGameState calls CConsole::RunBufferedCommands). Unlike probe `console`, which runs a command at once on
// the interface thread, a command run this way may use the game's random numbers (an effect that sets a relation).
// The answer goes to the game's console window, not here. Research; Mac arm64, game 1.21.0 only.
//   /probe?name=queue&arg=effect add_gold = 100
// Read whole before use (2026-11-20):
//   CConsole::_pInstance: the console (a global pointer).
//   CConsole::BufferCommand(CString const&): member, x0 the console, x1 the line; copies the line into a
//     one-element CPdxArray<CString> and assigns it to the console's queue (+8) unless commands are running (+0x14
//     not zero: it logs "You can't add new commands while the console is still running commands." and drops it),
//     and clears the byte +0x9a9. Returns nothing.
#include "game.h"
#include <string>

extern "C" void probe_run(const Services* sv, void* sink) {
    void* const* instance = (void* const*)sv->sym("__ZN8CConsole10_pInstanceE");
    auto buffer = (void (*)(void*, const std::string*))sv->sym("__ZN8CConsole13BufferCommandERK7CString");
    void* console = nullptr;
    if (!instance || !buffer || !sv->read(instance, &console, sizeof console) || !console) {
        sv->out(sink, "no console\n");
        return;
    }
    const std::string line = sv->arg;
    buffer(console, &line);
    sv->out(sink, "queued: %s\n", line.c_str());
}
