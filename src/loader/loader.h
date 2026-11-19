// The loader, in two parts. The loader is what gets into the game and stays for its whole run; it holds no mod logic.
//  - This header and shared.cpp: what is the same on every platform. Loading the mod's core library (host.h),
//    ticking it, replacing it while the game runs, restarting one that failed, running probes, and the dev server.
//  - One file per platform (src/mac/loader.cpp, src/win/loader.cpp): getting into the game, reaching its main
//    thread, reading its memory without faulting, naming an object's class, loading a library, catching a fault.
//    Those are the functions declared under "the platform's part" below.
#pragma once
#include <functional>
#include <string>

#include "host.h"

namespace loader {

struct Sink { std::string s; };

// ---- the platform's part ------------------------------------------------------------------------------------------
extern const char* const kLibraryExtension;     // ".dylib", ".dll"
extern const char* const kCoreLibrary;          // the core's file name in the install folder
void log(const char* fmt, ...) CK3A_PRINTF(1, 2);   // a line in <install folder>/loader.log
// What host.h's Services promises.
void* sym(const char* name);
const char* vtable_name(const void* object);
bool read(const void* addr, void* out, size_t n);
void zero_at_exit(void* addr, size_t n, void* game_atexit);
intptr_t slide();
// Runs work(). False when it faulted or threw; `why` then says how. Reentrant, and safe from two threads at once.
bool run_guarded(const std::function<void()>& work, std::string* why);
// Runs work on the game's main thread, between frames, under the guard, and returns what it wrote. A string
// starting TIMEOUT or HUNG when the main thread did not take it or did not come back.
std::string run_on_main(std::function<void(Sink&)> work);
// Loads a COPY of the library at `src` under a fresh name (so the system never hands back one it already has).
// Null and `error` when it cannot. `loaded_path` is the copy's.
void* load_copy(const std::string& src, const char* stem, std::string* loaded_path, std::string* error);
void* library_symbol(void* library, const char* name);
void unload(void* library, const std::string& loaded_path);
void set_env(const char* name, const char* value);   // null value: remove it
// Lines for /health that only the platform knows.
std::string health();

// ---- the shared part ----------------------------------------------------------------------------------------------
// The install folder: where the core, the locale files, the probes and the log are. Set by the platform at start.
std::string& dir();
// Whether the game's names are ready (the platform sets it when its index is built).
void set_indexed(bool indexed);
bool indexed();
// One tick, on the game's main thread. The first one loads the core.
void tick();
long ticks();
// The dev server: listens on 127.0.0.1:8772 and answers until the process ends. Returns at once, having logged
// why, when CK3ACCESS_DEV is not set: a player's game listens to nothing. Call it on a thread of its own.
void serve();

}  // namespace loader
