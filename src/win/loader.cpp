// The Windows loader's platform part (src/loader/loader.h; the core's life, the restart of a failed core and the dev
// server are src/loader/shared.cpp). It gets into the game in one of two ways, and is the same file for both:
//   - as a stand-in for a system library the game imports, beside ck3.exe (src/win/proxy_exports.h says which
//     and why): Windows looks beside the exe first, and this file's exports forward to the real library. Remove
//     the two files and the game is as it was. This is a player's install.
//   - loaded by ck3access_launch.exe (src/win/launch.cpp): a developer's run, the game's folder untouched.
//
// The game's main thread is reached with no hook in the game's code: a WH_GETMESSAGE hook on the thread that owns
// the game's window runs once on that thread and starts a thread timer there; the game's own message pump (SDL's)
// then calls the timer between frames. That is the Windows counterpart of the Mac's timer on the main queue.
//
// The Windows build of the game carries no names. What it has is RTTI: an object's class is read from its vtable's
// type information (vtable_name below), which needs no table and survives game patches. Functions and members have
// no such thing: they are in src/win/game_binding.cpp, per build.
//
// With CK3ACCESS_MUTE=1 it asks FMOD for the "no sound" output before the game initializes audio, by replacing
// one pointer in the game's import table (the game calls FMOD's Studio::System::initialize through it).
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "loader/loader.h"

using loader::Sink;

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "ws2_32.lib")

// ---- the exports of the system library this file stands in for, forwarded ----------------------------------------------
#include "win/proxy_exports.h"

static std::string& g_dir = loader::dir();
static uintptr_t g_base;          // the game's image: where ck3.exe is loaded
static uintptr_t g_image_size;
static DWORD g_main_thread;       // the thread that owns the game's window
static std::atomic<long> g_main_jobs{0};
static std::atomic<int> g_timer_calls{0};

const char* const loader::kLibraryExtension = ".dll";
const char* const loader::kCoreLibrary = "ck3access_core.dll";
intptr_t loader::slide() { return (intptr_t)g_base; }   // add an RVA to get the live address

void loader::log(const char* fmt, ...) {
    FILE* f = fopen((g_dir + "\\loader.log").c_str(), "a");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

// ---- what host.h's Services promises ---------------------------------------------------------------------------------
// The game exports next to nothing: this finds a name only among those few. The Windows binding goes by address.
void* loader::sym(const char* name) { return (void*)GetProcAddress((HMODULE)g_base, name); }

// Memory copied without faulting. ReadProcessMemory on oneself is the obvious way and was the first one here; on
// the Windows-on-ARM test machine it cost about 2 ms a call (seen 2026-11-18: the mod's own reading of the main
// menu, some nine thousand guarded reads, took 18 s). So: ask the system once what a region of memory is
// (VirtualQuery: committed, readable, not a guard page), remember the answer for the rest of the tick, and copy
// under a structured exception handler in case the region went away in between. A guard page is refused, never
// touched: touching one takes the guard away from some thread's stack.
struct Region { uintptr_t begin, end; };
static thread_local Region t_regions[16];
static thread_local int t_region_count, t_region_next;
static thread_local long t_region_tick = -1;

static bool readable(uintptr_t a, size_t n) {
    if (t_region_tick != loader::ticks()) { t_region_count = t_region_next = 0; t_region_tick = loader::ticks(); }
    for (uintptr_t at = a; at < a + n;) {
        bool found = false;
        for (int i = 0; i < t_region_count && !found; i++)
            if (at >= t_regions[i].begin && at < t_regions[i].end) { at = t_regions[i].end; found = true; }
        if (found) continue;
        MEMORY_BASIC_INFORMATION info;
        if (!VirtualQuery((const void*)at, &info, sizeof info)) return false;
        const DWORD kReadable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
        if (info.State != MEM_COMMIT || (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(info.Protect & kReadable)) return false;
        const Region region{(uintptr_t)info.BaseAddress, (uintptr_t)info.BaseAddress + info.RegionSize};
        t_regions[t_region_next] = region;
        t_region_next = (t_region_next + 1) % 16;
        if (t_region_count < 16) t_region_count++;
        at = region.end;
    }
    return true;
}

static bool copy_guarded(void* out, const void* addr, size_t n) {
    __try {
        memcpy(out, addr, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool loader::read(const void* addr, void* out, size_t n) {
    if (!addr || n == 0 || !readable((uintptr_t)addr, n)) return false;
    return copy_guarded(out, addr, n);
}

static bool in_image(uintptr_t p, size_t n = 1) { return p >= g_base && p + n <= g_base + g_image_size; }

// An object's class from MSVC's run-time type information, every step read through the kernel: the object's first
// word is its vtable; the word before the vtable points at a "complete object locator" inside the game's image,
// which holds (as offsets from the image's start) its own address, a check that it is one, and the type's
// descriptor; the descriptor's name starts 16 bytes in, ".?AVCPdxGuiTextbox@@". Returns that name: one pointer per
// class, valid for the game's whole run, or null for anything that is not an object of the game's.
const char* loader::vtable_name(const void* object) {
    struct Locator { uint32_t signature, offset, cd_offset; int32_t type_descriptor, class_descriptor, self; } col;
    uintptr_t vptr = 0, locator = 0;
    if (!object || !read(object, &vptr, sizeof vptr) || !in_image(vptr, 8) || (vptr & 7)) return nullptr;
    if (!read((const void*)(vptr - 8), &locator, sizeof locator) || !in_image(locator, sizeof col)) return nullptr;
    if (!read((const void*)locator, &col, sizeof col)) return nullptr;
    if (col.signature != 1 || g_base + (uint32_t)col.self != locator) return nullptr;
    const uintptr_t name = g_base + (uint32_t)col.type_descriptor + 16;
    char head[4];
    if (!in_image(name, 8) || !read((const void*)name, head, sizeof head) || memcmp(head, ".?A", 3) != 0) return nullptr;
    return (const char*)name;
}

// The game's exit bug (src/game/gui.cpp: a global whose destructor destroys widgets a second time) is cured as on the
// Mac: the global's first word is zeroed between the game's shutdown and its static destructors, and the
// destructor then does nothing. On the Mac that moment is an atexit function registered in mid-run. Here the
// game has its OWN C library, linked into ck3.exe, with its own exit list; this DLL's list runs after the game's
// destructors, too late. So the zeroing is registered on the game's list, through the game's own `atexit`, which
// the binding finds: functions registered later run first, and the global was registered when the game started.
// Seen 2026-11-19: with a tag tooltip made and no cure, Exit to Desktop ended in a heap-corruption crash
// (0xc0000374) where the Mac hangs; with none made, exit code 0.
struct ExitZero { void* addr; size_t n; };
static std::vector<ExitZero> g_exit_zero;
static std::mutex g_exit_zero_mutex;

static void on_game_exit() {
    for (const ExitZero& z : g_exit_zero) memset(z.addr, 0, z.n);
    loader::log("exit: cleared %zu global(s) of the game's before its destructors", g_exit_zero.size());
}

void loader::zero_at_exit(void* addr, size_t n, void* game_atexit) {
    if (!addr || n == 0 || n > 64) return;
    std::lock_guard<std::mutex> lock(g_exit_zero_mutex);
    for (const ExitZero& z : g_exit_zero)
        if (z.addr == addr) return;
    if (g_exit_zero.empty()) {
        if (!game_atexit) { loader::log("exit: no atexit of the game's was given; nothing will be cleared at exit"); return; }
        const int failed = reinterpret_cast<int (*)(void (*)())>(game_atexit)(on_game_exit);
        loader::log("exit: registered on the game's own exit list%s", failed ? ": IT REFUSED" : "");
        if (failed) return;
    }
    g_exit_zero.push_back({addr, n});
}

// ---- running our code under a fault guard --------------------------------------------------------------------------
// A bad pointer in a probe or in the core must not take the game down with the player's session: an access
// violation (or any other hardware exception) raised while guarded code runs comes back as a failed call. C++
// exceptions are left to the try/catch inside. (Unwinding from a hardware exception skips C++ destructors on the
// way; what leaks is the faulting call's own, once.)
static thread_local void* t_fault_addr;
static thread_local DWORD t_fault_code;
static thread_local uintptr_t t_fault_pc, t_fault_return;   // where it faulted, and its caller's return address

static int fault_filter(EXCEPTION_POINTERS* ep) {
    const DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code == 0xE06D7363) return EXCEPTION_CONTINUE_SEARCH;      // a C++ exception: not a fault
    if (code == EXCEPTION_BREAKPOINT || code == EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    t_fault_code = code;
    t_fault_pc = t_fault_return = 0;
    if (ep->ContextRecord) {        // one step up the stack, by the unwind information of the faulting function
        CONTEXT up = *ep->ContextRecord;
        t_fault_pc = up.Rip;
        DWORD64 image = 0;
        if (PRUNTIME_FUNCTION entry = RtlLookupFunctionEntry(up.Rip, &image, nullptr)) {
            void* handler_data = nullptr;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, up.Rip, entry, &up, &handler_data, &frame, nullptr);
            t_fault_return = up.Rip;
        } else {                    // a leaf: the return address is on top of the stack
            loader::read((const void*)up.Rsp, &t_fault_return, sizeof t_fault_return);
        }
    }
    t_fault_addr = code == EXCEPTION_ACCESS_VIOLATION && ep->ExceptionRecord->NumberParameters >= 2
                       ? (void*)ep->ExceptionRecord->ExceptionInformation[1] : ep->ExceptionRecord->ExceptionAddress;
    return EXCEPTION_EXECUTE_HANDLER;
}

static bool call_guarded(void (*fn)(void*), void* context) {
    __try {
        fn(context);
        return true;
    } __except (fault_filter(GetExceptionInformation())) {
        return false;
    }
}

bool loader::run_guarded(const std::function<void()>& work, std::string* why) {
    struct Call { const std::function<void()>* work; std::string* why; bool threw; } call{&work, why, false};
    const bool ran = call_guarded([](void* p) {
        Call* c = (Call*)p;
        try {
            (*c->work)();
        } catch (const std::exception& e) {
            c->threw = true;
            if (c->why) *c->why = std::string("THREW: ") + e.what();
        } catch (...) {
            c->threw = true;
            if (c->why) *c->why = "THREW a C++ exception";
        }
    }, &call);
    if (!ran) {
        // in the game's image: an address as tools/win_find.py takes it; anywhere else (the core, a system library): live
        char b[256], pc[32], from[32];
        const auto place = [](char (&out)[32], uintptr_t a) {
            if (in_image(a)) snprintf(out, sizeof out, "ck3+%#llx", (unsigned long long)(a - g_base));
            else snprintf(out, sizeof out, "%#llx", (unsigned long long)a);
        };
        place(pc, t_fault_pc);
        place(from, t_fault_return);
        snprintf(b, sizeof b, "FAULTED: exception %#lx at address %p (pc %s, return address %s)", (unsigned long)t_fault_code, t_fault_addr, pc, from);
        if (why) *why = b;
    }
    return ran && !call.threw;
}

// ---- the game's main thread ----------------------------------------------------------------------------------------
struct Job {
    std::function<void(Sink&)> work;
    Sink sink;
    HANDLE done = nullptr;
    std::atomic<int> state{0};      // 0 queued, 1 picked up by the main thread, 2 given up on before it started
};
static std::mutex g_jobs_mutex;
static std::vector<Job*> g_jobs;

static void run_jobs() {
    std::vector<Job*> jobs;
    {
        std::lock_guard<std::mutex> lock(g_jobs_mutex);
        jobs.swap(g_jobs);
    }
    for (Job* job : jobs) {
        int expected = 0;
        if (!job->state.compare_exchange_strong(expected, 1)) { CloseHandle(job->done); delete job; continue; }   // abandoned
        std::string why;
        if (!loader::run_guarded([job] { job->work(job->sink); }, &why)) job->sink.s += "\n" + why + "\n";
        g_main_jobs++;
        SetEvent(job->done);
    }
}

std::string loader::run_on_main(std::function<void(Sink&)> work) {
    Job* job = new Job;
    job->work = std::move(work);
    job->done = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    {
        std::lock_guard<std::mutex> lock(g_jobs_mutex);
        g_jobs.push_back(job);
    }
    if (WaitForSingleObject(job->done, 20000) != WAIT_OBJECT_0) {
        int expected = 0;
        if (job->state.compare_exchange_strong(expected, 2))
            return "TIMEOUT: the main thread did not pick the job up in 20 s (not pumping messages: loading, or stalled)\n";
        if (WaitForSingleObject(job->done, 60000) != WAIT_OBJECT_0)
            return "HUNG: the job started on the main thread and has not returned after 80 s\n" + job->sink.s;
    }
    std::string result = job->sink.s;
    CloseHandle(job->done);
    delete job;
    return result;
}

// Called by the game's own message pump, on its main thread, about 60 times a second.
static void CALLBACK on_timer(HWND, UINT, UINT_PTR, DWORD) {
    g_timer_calls++;
    run_jobs();
    if (loader::indexed()) loader::tick();
}

// Runs on the game's main thread the first time it takes a message after the hook is set: starts the timer THERE
// (a thread timer belongs to the thread that makes it), and nothing else, ever.
static std::atomic<bool> g_timer_started{false};
static std::atomic<long> g_messages{0};
static LRESULT CALLBACK on_message(int code, WPARAM wparam, LPARAM lparam) {
    g_messages++;
    if (code >= 0 && !g_timer_started.exchange(true)) {
        const UINT_PTR id = SetTimer(nullptr, 0, 16, on_timer);
        loader::log("tick: timer %s on thread %lu", id ? "started" : "COULD NOT BE STARTED", GetCurrentThreadId());
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

// ---- libraries -----------------------------------------------------------------------------------------------------
void* loader::load_copy(const std::string& src, const char* stem, std::string* loaded_path, std::string* error) {
    static std::atomic<int> counter{0};
    char uniq[1024];
    snprintf(uniq, sizeof uniq, "%s\\loaded\\%s_%lu_%d.dll", g_dir.c_str(), stem, GetCurrentProcessId(), ++counter);
    CreateDirectoryA((g_dir + "\\loaded").c_str(), nullptr);
    if (!CopyFileA(src.c_str(), uniq, FALSE)) { *error = "cannot copy " + src; return nullptr; }
    HMODULE h = LoadLibraryA(uniq);
    if (!h) { *error = "LoadLibrary failed, error " + std::to_string(GetLastError()); DeleteFileA(uniq); return nullptr; }
    *loaded_path = uniq;
    return h;
}
void* loader::library_symbol(void* library, const char* name) { return (void*)GetProcAddress((HMODULE)library, name); }
void loader::unload(void* library, const std::string& loaded_path) {
    FreeLibrary((HMODULE)library);
    DeleteFileA(loaded_path.c_str());
}
void loader::set_env(const char* name, const char* value) { _putenv_s(name, value ? value : ""); }
std::string loader::health() {
    char b[256];
    HWND front = GetForegroundWindow();
    DWORD front_pid = 0;
    GetWindowThreadProcessId(front, &front_pid);
    snprintf(b, sizeof b, "pid %lu\nimage base %#llx\nmain thread %lu\ntimer calls %d\nmessages taken %ld\nthe game %s the foreground window\nmain-thread jobs run %ld\n",
             GetCurrentProcessId(), (unsigned long long)g_base, g_main_thread, g_timer_calls.load(), g_messages.load(),
             front_pid == GetCurrentProcessId() ? "has" : "does not have", g_main_jobs.load());
    return b;
}

// ---- FMOD: silence a dev run ---------------------------------------------------------------------------------------
typedef int (*StudioInitialize)(void* self, int maxchannels, unsigned studioflags, unsigned flags, void* extra);
static StudioInitialize g_real_initialize;
static const char kInitializeName[] = "?initialize@System@Studio@FMOD@@QEAA?AW4FMOD_RESULT@@HIIPEAX@Z";

static int my_studio_initialize(void* self, int maxchannels, unsigned studioflags, unsigned flags, void* extra) {
    HMODULE studio = GetModuleHandleA("fmodstudio.dll"), core_lib = GetModuleHandleA("fmod.dll");
    auto get_core = (int (*)(const void*, void**))(studio ? GetProcAddress(studio, "?getCoreSystem@System@Studio@FMOD@@QEBA?AW4FMOD_RESULT@@PEAPEAV13@@Z") : nullptr);
    auto set_output = (int (*)(void*, int))(core_lib ? GetProcAddress(core_lib, "?setOutput@System@FMOD@@QEAA?AW4FMOD_RESULT@@W4FMOD_OUTPUTTYPE@@@Z") : nullptr);
    void* core = nullptr;
    const int r1 = get_core ? get_core(self, &core) : -1;
    const int r2 = core && set_output ? set_output(core, 2 /* FMOD_OUTPUTTYPE_NOSOUND */) : -1;
    const int r = g_real_initialize(self, maxchannels, studioflags, flags, extra);
    loader::log("fmod: getCoreSystem=%d setOutput(NOSOUND)=%d, Studio::System::initialize -> %d", r1, r2, r);
    return r;
}

// Replaces the game's import-table pointer to FMOD's Studio::System::initialize. Only kernel32 is used: this runs
// while the process is still being set up.
static bool mute_fmod() {
    const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
    const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return false;
    for (const auto* imp = (const IMAGE_IMPORT_DESCRIPTOR*)(g_base + dir.VirtualAddress); imp->Name; imp++) {
        if (_stricmp((const char*)(g_base + imp->Name), "fmodstudio.dll") != 0 || !imp->OriginalFirstThunk) continue;
        const auto* names = (const IMAGE_THUNK_DATA64*)(g_base + imp->OriginalFirstThunk);
        auto* slots = (IMAGE_THUNK_DATA64*)(g_base + imp->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++) {
            if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)) continue;
            const auto* by_name = (const IMAGE_IMPORT_BY_NAME*)(g_base + names->u1.AddressOfData);
            if (strcmp(by_name->Name, kInitializeName) != 0) continue;
            DWORD old = 0;
            if (!VirtualProtect(&slots->u1.Function, sizeof(void*), PAGE_READWRITE, &old)) return false;
            g_real_initialize = (StudioInitialize)slots->u1.Function;
            slots->u1.Function = (ULONGLONG)my_studio_initialize;
            VirtualProtect(&slots->u1.Function, sizeof(void*), old, &old);
            return true;
        }
    }
    return false;
}

// ---- start ---------------------------------------------------------------------------------------------------------
static BOOL CALLBACK find_window(HWND window, LPARAM out) {
    DWORD pid = 0;
    const DWORD thread = GetWindowThreadProcessId(window, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(window) || GetWindow(window, GW_OWNER)) return TRUE;
    char cls[64] = {};
    GetClassNameA(window, cls, sizeof cls);
    if (!strcmp(cls, "ConsoleWindowClass") || !strcmp(cls, "IME")) return TRUE;
    *(DWORD*)out = thread;
    return FALSE;
}

static bool g_muted_fmod;
static DWORD WINAPI worker(void*) {
    loader::log("---- loaded into pid %lu: ck3.exe at %#llx, %llu bytes; fmod %s", GetCurrentProcessId(), (unsigned long long)g_base,
                (unsigned long long)g_image_size, g_muted_fmod ? "will be asked for no sound" : "untouched");
    loader::set_indexed(true);      // nothing to index: classes are named from RTTI as they are met
    // The game's main thread is the one that owns its window; the window comes up some seconds in.
    for (int i = 0; i < 1200 && !g_main_thread; i++) {
        EnumWindows(find_window, (LPARAM)&g_main_thread);
        if (!g_main_thread) Sleep(100);
    }
    if (!g_main_thread) loader::log("tick: no window of the game's appeared in two minutes; the mod is not ticking");
    else if (!SetWindowsHookExA(WH_GETMESSAGE, on_message, nullptr, g_main_thread)) loader::log("tick: SetWindowsHookEx failed, error %lu", GetLastError());
    else {
        loader::log("tick: hook set on the window's thread %lu", g_main_thread);
        PostThreadMessageA(g_main_thread, WM_NULL, 0, 0);
    }
    loader::serve();
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, sizeof exe);
    const char* base = strrchr(exe, '\\');
    if (!base || _stricmp(base + 1, "ck3.exe") != 0) return TRUE;      // some other program found this library
    // Once per process: the stand-in beside the game and the launcher may both bring this file in (as two modules,
    // under two names), and two loaders would be two mods.
    char already[8] = {};
    if (GetEnvironmentVariableA("CK3ACCESS_LOADER", already, sizeof already) && already[0]) return TRUE;
    SetEnvironmentVariableA("CK3ACCESS_LOADER", "1");
    g_base = (uintptr_t)GetModuleHandleA(nullptr);
    const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
    g_image_size = ((const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew))->OptionalHeader.SizeOfImage;
    // The install folder: CK3ACCESS_DIR, else %LOCALAPPDATA%\CK3Access\dev.
    char buf[MAX_PATH] = {};
    if (GetEnvironmentVariableA("CK3ACCESS_DIR", buf, sizeof buf) && buf[0]) g_dir = buf;
    else if (GetEnvironmentVariableA("LOCALAPPDATA", buf, sizeof buf)) g_dir = std::string(buf) + "\\CK3Access\\dev";
    char mute[8] = {};
    if (GetEnvironmentVariableA("CK3ACCESS_MUTE", mute, sizeof mute) && mute[0]) g_muted_fmod = mute_fmod();
    CloseHandle(CreateThread(nullptr, 0, worker, nullptr, 0, nullptr));
    return TRUE;
}
