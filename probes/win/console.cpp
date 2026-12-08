// probes/console.cpp for Windows: one command of the game's console, run as the console runs it, and its answer printed
// (research, and the state-making of `walk.py ingame --win`). Windows x64, Steam build 27144411 ONLY: it checks the
// program file's two numbers before it calls anything.
// Read whole on the Mac (probes/console.cpp says what each does and why the lock is taken first), and found here through
// CConsole::RunCommandNow @0x3f00bb0 ("Running console command: %s"):
//   CConsoleCmdManager::AccessInstance @0x4576b70: no argument, returns the manager.
//   CConsoleCmdManager::Execute @0x4576d20: member, rcx the manager, rdx the result's room { bool; string at +8 }, r8 the
//     words, a CPdxArray<CString> it only reads: so the array here is the mod's own, of strings laid out alike.
//   The manager's bytes +0xf0 (not debug mode) and +0xf1 (ironman or multiplayer).
//   CScopedGameStateLock: src/win/game_binding.cpp.
#include <windows.h>

#include <string>
#include <vector>

#include "host.h"

namespace {
struct Words { const std::string* data; int capacity, count; void* allocator; };
struct Answer { unsigned char ok, pad[7]; unsigned char text[32]; };
struct Run {
    void* (*execute)(void* manager, Answer* out, const Words* words);
    void* manager;
    const Words* words;
    Answer answer;
};
void run_command(void* ctx) {
    Run* r = static_cast<Run*>(ctx);
    r->execute(r->manager, &r->answer, r->words);
}
}  // namespace

extern "C" __declspec(dllexport) void probe_run(const Services* sv, void* sink) {
    const auto base = static_cast<uintptr_t>(sv->slide);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != 0x6B12B683 || nt->OptionalHeader.SizeOfImage != 0x07057000)
        return sv->out(sink, "this probe is for another build of the game\n");
    const auto access = reinterpret_cast<void* (*)()>(base + 0x4576b70);
    const auto lock = reinterpret_cast<void (*)(void*, int, const char*)>(base + 0x3eb2100);
    const auto unlock = reinterpret_cast<void (*)(void*)>(base + 0x3eb2230);
    std::vector<std::string> parts;
    std::string line = sv->arg ? sv->arg : "";
    for (size_t from = 0; from < line.size();) {
        const size_t to = line.find(' ', from);
        const std::string part = line.substr(from, to == std::string::npos ? to : to - from);
        if (!part.empty()) parts.push_back(part);
        if (to == std::string::npos) break;
        from = to + 1;
    }
    if (parts.empty()) return sv->out(sink, "usage: probe console '<command>', e.g. 'help'\n");
    const Words words{parts.data(), static_cast<int>(parts.size()), static_cast<int>(parts.size()), nullptr};
    Run run{reinterpret_cast<void* (*)(void*, Answer*, const Words*)>(base + 0x4576d20), access(), &words, {}};
    const auto* m = static_cast<const unsigned char*>(run.manager);
    sv->out(sink, "console: %s%s\n", m[0xf0] ? "not debug mode" : "debug mode", m[0xf1] ? ", ironman or multiplayer" : "");
    alignas(16) unsigned char held[0x48] = {};
    lock(held, 2, "ck3access console probe");
    char why[256] = {};
    const bool ran = sv->guarded(run_command, &run, why, sizeof why);
    unlock(held);   // whatever happened inside: a lock left held hangs the game's next load
    if (!ran) return sv->out(sink, "the command %s; the game-state lock was released\n", why);
    size_t size = 0, capacity = 0;
    memcpy(&size, run.answer.text + 16, 8);
    memcpy(&capacity, run.answer.text + 24, 8);
    const char* text = reinterpret_cast<const char*>(run.answer.text);
    if (capacity > 15) memcpy(&text, run.answer.text, 8);
    // the answer's string is the game's and is left to leak (a few bytes per run of a research tool)
    sv->out(sink, "%s: %.*s\n", run.answer.ok ? "succeeded" : "failed", static_cast<int>(size > 20000 ? 20000 : size), text);
}
