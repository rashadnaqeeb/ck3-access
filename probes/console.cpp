// One command of the game's console, run as the console runs it, and its answer printed (research; Mac arm64, game
// 1.21.0 only).
//   /probe?name=console&arg=effect add_gold = 100
// Most commands answer "Command available only for developers." unless the game was started with -debug_mode
// (`ck3.py launch -- -debug_mode`); every command is refused in ironman and multiplayer.
// Read whole before use (2026-11-20):
//   CConsole::RunCommandNow(CString const&): writes the console's history file, splits the line on spaces with
//     NPdxStringUtils::Split, calls CConsoleCmdManager::AccessInstance()->Execute(words), adds each line of the
//     answer to the console window, UpdateGUI. This probe does the middle of that and prints the answer instead.
//   CConsoleCmdManager::AccessInstance(): static, makes the manager on first use, returns it.
//   CConsoleCmdManager::Execute(CPdxArray<CString,int> const&): member, x0 the manager, x1 the words, returns
//     through x8 { bool succeeded; CString answer at +8 } (0x20 bytes). The manager's +0xd0 byte set = not debug
//     mode ("Command available only for developers." for a command not flagged for players), +0xd1 set = ironman or
//     multiplayer. Finds the command by its first word, else a tweakable of that name, else "Unknown command".
//   NPdxStringUtils::Split(CString const&, char): static, x0 the line, w1 the separator, returns through x8 a
//     CPdxArray<CString,int> { CString* data +0; int capacity +8; int count +0xc; allocator* +0x10 } (0x18 bytes).
// The arrays and strings the game made are left to leak (a few bytes per run of a research tool).
#include "game.h"
#include <string>

namespace {
struct Words { void* data; int capacity; int count; void* allocator; };
struct Answer { uint8_t ok; uint8_t pad[7]; unsigned char text[24]; };
using SplitFn = Words (*)(const std::string* line, char sep);
using AccessFn = void* (*)();
using ExecuteFn = Answer (*)(void* manager, const Words* words);
}  // namespace

extern "C" void probe_run(const Services* sv, void* sink) {
    auto split = (SplitFn)sv->sym("__ZN15NPdxStringUtils5SplitERK7CStringc");
    auto access = (AccessFn)sv->sym("__ZN18CConsoleCmdManager14AccessInstanceEv");
    auto execute = (ExecuteFn)sv->sym("__ZN18CConsoleCmdManager7ExecuteERK9CPdxArrayI7CStringiE");
    if (!split || !access || !execute) {
        sv->out(sink, "a symbol is missing: split %p access %p execute %p\n", (void*)split, (void*)access,
                (void*)execute);
        return;
    }
    std::string line = sv->arg ? sv->arg : "";
    if (line.empty()) {
        sv->out(sink, "usage: probe console '<command>', e.g. 'help'\n");
        return;
    }
    void* manager = access();
    uint8_t not_debug = 0, locked = 0;
    game::rd(sv, manager, 0xd0, &not_debug);
    game::rd(sv, manager, 0xd1, &locked);
    sv->out(sink, "console: %s%s\n", not_debug ? "not debug mode" : "debug mode",
            locked ? ", ironman or multiplayer" : "");
    Words words = split(&line, ' ');
    Answer a = execute(manager, &words);
    sv->out(sink, "%s: %s\n", a.ok ? "succeeded" : "failed", game::str(sv, a.text, 20000).c_str());
}
