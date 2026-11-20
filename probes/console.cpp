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
//   CScopedGameStateLock C1(EGameStateAccess, char const*) / D1 (docs/game-facts.md, "Game state and threads"): the
//     `effect` command (ReadAndExecuteEffect, read 2026-11-20) takes it with access 2 around CJominiEffect::Execute.
//     On 2026-11-20 an effect (start_scheme) FAULTED inside Execute; the loader's guard caught the fault and the
//     lock was never released: the next save loaded hung for good, its loading thread waiting for the lock. So this
//     probe takes the lock (access 2) first, which the command's own then nests into without taking anything, runs
//     the command under a guard of its own (Services::guarded), and releases the lock whatever happened. What a
//     faulted effect did before it faulted, and the "humans read-only" switch it had turned off, stay as they are.
// The arrays and strings the game made are left to leak (a few bytes per run of a research tool).
#include "game.h"
#include <string>

namespace {
struct Words { void* data; int capacity; int count; void* allocator; };
struct Answer { uint8_t ok; uint8_t pad[7]; unsigned char text[24]; };
using SplitFn = Words (*)(const std::string* line, char sep);
using AccessFn = void* (*)();
using ExecuteFn = Answer (*)(void* manager, const Words* words);
using LockFn = void (*)(void* self, int access, const char* label);
using UnlockFn = void (*)(void* self);

struct Run {
    ExecuteFn execute;
    void* manager;
    const Words* words;
    Answer answer;
};
void run_command(void* ctx) {
    Run* r = static_cast<Run*>(ctx);
    r->answer = r->execute(r->manager, r->words);
}
}  // namespace

extern "C" void probe_run(const Services* sv, void* sink) {
    auto split = (SplitFn)sv->sym("__ZN15NPdxStringUtils5SplitERK7CStringc");
    auto access = (AccessFn)sv->sym("__ZN18CConsoleCmdManager14AccessInstanceEv");
    auto execute = (ExecuteFn)sv->sym("__ZN18CConsoleCmdManager7ExecuteERK9CPdxArrayI7CStringiE");
    auto lock = (LockFn)sv->sym("__ZN20CScopedGameStateLockC1E16EGameStateAccessPKc");
    auto unlock = (UnlockFn)sv->sym("__ZN20CScopedGameStateLockD1Ev");
    if (!split || !access || !execute || !lock || !unlock || sv->abi < 5 || !sv->guarded) {
        sv->out(sink, "a symbol is missing (or the loader is older than abi 5): split %p access %p execute %p lock %p "
                "unlock %p\n", (void*)split, (void*)access, (void*)execute, (void*)lock, (void*)unlock);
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
    alignas(16) unsigned char held[0x48] = {};
    lock(held, 2, "ck3access console probe");
    Run run{execute, manager, &words, {}};
    char why[160] = {};
    const bool ran = sv->guarded(run_command, &run, why, sizeof why);
    unlock(held);   // whatever happened inside: a lock left held hangs the game's next load
    if (!ran) {
        sv->out(sink, "the command %s; the game-state lock was released\n", why);
        return;
    }
    sv->out(sink, "%s: %s\n", run.answer.ok ? "succeeded" : "failed", game::str(sv, run.answer.text, 20000).c_str());
}
