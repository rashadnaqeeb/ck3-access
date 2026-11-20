// The contract between the loader (src/loader/, with src/mac/loader.cpp or src/win/loader.cpp) and what it loads into the game: the mod's core library and
// the one-shot research probes. The loader stays in the game for its whole run; the core and the probes are loaded,
// and the core reloaded, while the game runs.
//
// The core (libck3access_core.dylib; ck3access_core.dll on Windows) exports, all called on the game's main thread:
//   int  ck3a_start(const Services* sv);    0 = started. Called once after each load.
//   void ck3a_tick(void);                   about 60 times a second, between the game's frames.
//   void ck3a_stop(void);                   before the library is unloaded: end threads, remove anything installed in
//                                           the game. After it returns nothing of the core may run. Never tear down
//                                           from a static destructor instead.
//   void ck3a_command(const char* name, const char* arg, void* sink);   a dev-server request; answer with sv->out.
//
// A probe is one .cpp exporting   extern "C" void probe_run(const Services* sv, void* sink);
// run once inside the live game with:  uv run tools/ck3.py probe <probe>   (the loader's dev server, dev runs only)
// on the main thread (or on the server thread with &thread=here), under a fault guard.
#pragma once
#include <cstddef>
#include <cstdint>

#include "platform.h"

struct Services {
    int abi;                                                // bump on any change below
    intptr_t slide;                                         // add to a file address to get the live address
    void* (*sym)(const char* mangled);                      // live address of a symbol of the game, or null
    const char* (*vtable_name)(const void* object);         // "__ZTV13CPdxGuiWidget" for an object's vptr, or null
    bool (*read)(const void* addr, void* out, size_t n);    // copy memory without faulting; false if unreadable
    void (*out)(void* sink, const char* fmt, ...) CK3A_PRINTF(2, 3);   // text back to the caller
    const char* arg;                                        // the request's &arg= value ("" if none; "" for the core)
    const char* dir;                                        // the install folder (the loader's own)
    void (*log)(const char* fmt, ...) CK3A_PRINTF(1, 2);   // a line in loader.log
    // Zero `n` bytes of the game's memory at `addr` when the process exits, after the game's own shutdown and
    // before the destructors of the game's global objects run: for a global of the game whose destructor is not
    // safe (the one known case is in src/game/gui.cpp). Asking again for the same address changes nothing.
    // `game_atexit`: where the game's exit list is not the loader's (Windows: the game carries its own C library,
    // and a DLL's exit functions run after the game's destructors), the game's own `atexit`, through which the
    // zeroing is put on the game's list; null where the process has one list (the Mac).
    void (*zero_at_exit)(void* addr, size_t n, void* game_atexit);
    // Runs work(ctx) under a fault guard of its own, inside whatever guard the caller already runs under: false when
    // it faulted (`why`, when given room, says how). For a call into the game that takes something it must give
    // back: the caller takes it first and gives it back after, whether or not the call faulted. The console's
    // `effect` command holds the game-state lock around the effect, and an effect that faulted under the outer guard
    // alone left the lock held for good: the next save loaded waited for it forever (2026-11-20).
    bool (*guarded)(void (*work)(void* ctx), void* ctx, char* why, size_t why_size);
};
inline constexpr int kServicesAbi = 5;

typedef void (*ProbeFn)(const Services*, void*);
