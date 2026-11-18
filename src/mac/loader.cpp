// The Mac loader. Injected into ck3 with DYLD_INSERT_LIBRARIES; stays for the whole run of the game. It holds no mod
// logic: it indexes the game's own symbol table, loads the mod's core library (host.h) and ticks it on the game's
// main thread, and can replace the core with a newly built one while the game runs (/reload). No code is patched and
// no function is hooked: the main thread is reached through the main dispatch queue, which the game's event pump
// drains between frames.
//
// A core that fails in its tick (a fault, or something thrown) is stopped and, a second later, loaded afresh: the
// player hears one line and the screen again. Three failures inside two minutes and the loader gives up, with one
// last spoken line. See "a core that fails".
//
// Dev facilities, ONLY with CK3ACCESS_DEV=1 in the game's environment (tools/mac/run.sh sets it; a player's game
// has none of this): a loopback text server on 127.0.0.1:8772 (/health, /sym, /probe, /core, /reload) and one-shot
// probe libraries. Every request must carry the header `X-CK3Access: dev`: the server can press keys in the game,
// and a web page open in a browser can make the browser send a plain request to a loopback port, but not one with
// a header of its own. With CK3ACCESS_MUTE=1 the loader asks FMOD for the "no sound" output before the game
// initializes audio; with CK3ACCESS_NOFOCUS=1 it refuses the app's self-activation.
#include <arpa/inet.h>
#include <atomic>
#include <copyfile.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <exception>
#include <functional>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <netinet/in.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <unordered_map>

#include "host.h"

static std::string g_dir;
static intptr_t g_slide;
static std::unordered_map<std::string_view, uint64_t> g_syms;       // mangled name -> file address
static std::unordered_map<uintptr_t, const char*> g_vtables;        // live vptr value -> "__ZTV..." name
static std::atomic<bool> g_indexed{false};
static std::atomic<long> g_main_jobs{0};
static bool g_is_game;

static void vlogf(const char* fmt, va_list ap) {
    FILE* f = fopen((g_dir + "/loader.log").c_str(), "a");
    if (!f) return;
    vfprintf(f, fmt, ap);
    fputc('\n', f);
    fclose(f);
}
static void logf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void logf(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vlogf(fmt, ap);
    va_end(ap);
}

// ---- FMOD: silence a dev run -----------------------------------------------------------------------------------
extern "C" int fmod_studio_initialize(void* self, int maxchannels, unsigned studioflags, unsigned flags, void* extra)
    asm("__ZN4FMOD6Studio6System10initializeEijjPv");
extern "C" int fmod_studio_get_core(const void* self, void** core) asm("__ZNK4FMOD6Studio6System13getCoreSystemEPPNS_6SystemE");
extern "C" int fmod_system_set_output(void* self, int type) asm("__ZN4FMOD6System9setOutputE15FMOD_OUTPUTTYPE");

static int my_studio_initialize(void* self, int maxchannels, unsigned studioflags, unsigned flags, void* extra) {
    if (g_is_game && getenv("CK3ACCESS_MUTE")) {
        void* core = nullptr;
        int r1 = fmod_studio_get_core(self, &core);
        int r2 = core ? fmod_system_set_output(core, 2 /* FMOD_OUTPUTTYPE_NOSOUND */) : -1;
        logf("fmod: getCoreSystem=%d setOutput(NOSOUND)=%d", r1, r2);
    }
    int r = fmod_studio_initialize(self, maxchannels, studioflags, flags, extra);
    logf("fmod: Studio::System::initialize -> %d", r);
    return r;
}
__attribute__((used)) static struct { const void* replacement; const void* original; } g_interpose[]
    __attribute__((section("__DATA,__interpose"))) = {{(const void*)my_studio_initialize, (const void*)fmod_studio_initialize}};

// ---- no focus stealing: a dev run must not pull the keyboard away from the user's screen reader ---------------------
// SDL activates the app when it finishes launching and when it raises a window (and activates the Dock first). With
// CK3ACCESS_NOFOCUS=1 those Objective-C methods are replaced, in this process only, with ones that do nothing. This
// swaps method implementations through the runtime; no code is patched.
static std::atomic<int> g_activations_refused{0};
static void refuse_activate_bool(id, SEL, BOOL) { g_activations_refused++; }
static void refuse_activate(id, SEL) { g_activations_refused++; }
static BOOL refuse_activate_options(id, SEL, unsigned long) { g_activations_refused++; return NO; }

static void install_nofocus() {
    struct { const char* cls; const char* sel; IMP imp; } targets[] = {
        {"NSApplication", "activateIgnoringOtherApps:", (IMP)refuse_activate_bool},
        {"NSApplication", "activate", (IMP)refuse_activate},
        {"NSRunningApplication", "activateWithOptions:", (IMP)refuse_activate_options},
    };
    for (auto& t : targets) {
        Class c = objc_getClass(t.cls);
        Method m = c ? class_getInstanceMethod(c, sel_registerName(t.sel)) : nullptr;
        if (m) method_setImplementation(m, t.imp);
        logf("nofocus: -[%s %s] %s", t.cls, t.sel, m ? "replaced" : "NOT FOUND");
    }
}

// ---- the game's symbol table -----------------------------------------------------------------------------------
static void build_index() {
    // The main executable is NOT image 0 here: with DYLD_INSERT_LIBRARIES the inserted library came first (seen
    // 2026-11-18: image 0 had 65 symbols, ours). Pick the image whose type is "executable".
    const mach_header_64* mh = nullptr;
    for (uint32_t i = 0; i < _dyld_image_count(); i++) {
        auto* h = (const mach_header_64*)_dyld_get_image_header(i);
        if (h && h->filetype == MH_EXECUTE) {
            mh = h;
            g_slide = _dyld_get_image_vmaddr_slide(i);
            logf("index: main executable is image %u: %s", i, _dyld_get_image_name(i));
            break;
        }
    }
    if (!mh) { logf("index: no executable image found"); return; }
    const segment_command_64* linkedit = nullptr;
    const symtab_command* st = nullptr;
    auto* lc = (const load_command*)(mh + 1);
    for (uint32_t i = 0; i < mh->ncmds; i++, lc = (const load_command*)((const char*)lc + lc->cmdsize)) {
        if (lc->cmd == LC_SEGMENT_64 && !strcmp(((const segment_command_64*)lc)->segname, "__LINKEDIT"))
            linkedit = (const segment_command_64*)lc;
        if (lc->cmd == LC_SYMTAB) st = (const symtab_command*)lc;
    }
    if (!linkedit || !st) { logf("index: no __LINKEDIT or LC_SYMTAB"); return; }
    uintptr_t base = g_slide + linkedit->vmaddr - linkedit->fileoff;
    auto* syms = (const nlist_64*)(base + st->symoff);
    const char* strs = (const char*)(base + st->stroff);
    g_syms.reserve(2600000);
    for (uint32_t i = 0; i < st->nsyms; i++) {
        const nlist_64& n = syms[i];
        if ((n.n_type & N_STAB) || (n.n_type & N_TYPE) != N_SECT) continue;
        const char* name = strs + n.n_un.n_strx;
        g_syms.emplace(std::string_view(name), n.n_value);
        if (!strncmp(name, "__ZTV", 5)) g_vtables.emplace((uintptr_t)(n.n_value + g_slide + 16), name);
    }
    logf("index: slide %#lx, %zu symbols, %zu vtables, of %u entries", (long)g_slide, g_syms.size(), g_vtables.size(), st->nsyms);
    g_indexed = true;
}

static void* sv_sym(const char* mangled) {
    auto it = g_syms.find(std::string_view(mangled));
    return it == g_syms.end() ? nullptr : (void*)(uintptr_t)(it->second + g_slide);
}

static bool sv_read(const void* addr, void* out, size_t n) {
    mach_vm_size_t got = 0;
    return mach_vm_read_overwrite(mach_task_self(), (mach_vm_address_t)addr, n, (mach_vm_address_t)out, &got) == KERN_SUCCESS && got == n;
}

static const char* sv_vtable_name(const void* object) {
    uintptr_t vptr = 0;
    if (!sv_read(object, &vptr, sizeof vptr)) return nullptr;
    auto it = g_vtables.find(vptr);
    return it == g_vtables.end() ? nullptr : it->second;
}

struct Sink { std::string s; };
static void sv_out(void* sink, const char* fmt, ...) {
    char buf[8192];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > 0) ((Sink*)sink)->s.append(buf, (size_t)n < sizeof buf ? (size_t)n : sizeof buf - 1);
}

// ---- running our code under a fault guard --------------------------------------------------------------------------
// A bad pointer in a probe or in the core must not take the game down with the player's session: SIGSEGV and SIGBUS
// raised while guarded code runs come back here as a failed call. (Jumping out of a signal handler skips C++
// destructors on the way; what leaks is the faulting call's own, once.)
static thread_local sigjmp_buf* t_jmp;
static thread_local void* t_fault_addr;
static thread_local int t_fault_sig;
static struct sigaction g_old_segv, g_old_bus;

static void on_fault(int sig, siginfo_t* si, void*) {
    if (t_jmp) {
        t_fault_addr = si->si_addr;
        t_fault_sig = sig;
        siglongjmp(*t_jmp, 1);
    }
    // not our code's fault: put the previous handlers back and let the instruction fault again into them
    sigaction(SIGSEGV, &g_old_segv, nullptr);
    sigaction(SIGBUS, &g_old_bus, nullptr);
}

// Runs work(). False when it faulted or threw; `why` then says how. Reentrant (a guarded job may run guarded core
// calls) and safe from two threads at once (the tick on the main thread, a probe on the server thread): the handlers
// are installed by the first guard in and removed by the last one out. They are not left installed between calls
// because the game may install its own later, which would silently replace ours.
static pthread_mutex_t g_guard_mutex = PTHREAD_MUTEX_INITIALIZER;
static int g_guard_depth;

static bool run_guarded(const std::function<void()>& work, std::string* why) {
    pthread_mutex_lock(&g_guard_mutex);
    if (g_guard_depth++ == 0) {
        struct sigaction sa {};
        sa.sa_sigaction = on_fault;
        sa.sa_flags = SA_SIGINFO | SA_NODEFER;
        sigemptyset(&sa.sa_mask);
        sigaction(SIGSEGV, &sa, &g_old_segv);
        sigaction(SIGBUS, &sa, &g_old_bus);
    }
    pthread_mutex_unlock(&g_guard_mutex);
    sigjmp_buf* const outer = t_jmp;
    bool ok = true;
    sigjmp_buf jb;
    if (sigsetjmp(jb, 1) == 0) {
        t_jmp = &jb;
        try {
            work();
        } catch (const std::exception& e) {
            ok = false;
            if (why) *why = std::string("THREW: ") + e.what();
        } catch (...) {
            ok = false;
            if (why) *why = "THREW a C++ exception";
        }
    } else {
        ok = false;
        char b[128];
        snprintf(b, sizeof b, "FAULTED: signal %d at address %p", t_fault_sig, t_fault_addr);
        if (why) *why = b;
    }
    t_jmp = outer;
    pthread_mutex_lock(&g_guard_mutex);
    if (--g_guard_depth == 0) {
        sigaction(SIGSEGV, &g_old_segv, nullptr);
        sigaction(SIGBUS, &g_old_bus, nullptr);
    }
    pthread_mutex_unlock(&g_guard_mutex);
    return ok;
}

struct Job {
    std::function<void(Sink&)> work;
    Sink sink;
    dispatch_semaphore_t done;
    std::atomic<int> state{0};      // 0 queued, 1 picked up by the main thread, 2 given up on before it started
    bool on_main = false;
};

static void main_job(void* p) {
    Job* job = (Job*)p;
    int expected = 0;
    if (!job->state.compare_exchange_strong(expected, 1)) { delete job; return; }   // abandoned: never run it late
    job->on_main = pthread_main_np() != 0;
    std::string why;
    if (!run_guarded([job] { job->work(job->sink); }, &why)) job->sink.s += "\n" + why + "\n";
    g_main_jobs++;
    dispatch_semaphore_signal(job->done);
}

// Runs work on the game's main thread, between frames, and returns what it wrote.
static std::string run_on_main(std::function<void(Sink&)> work) {
    Job* job = new Job;
    job->work = std::move(work);
    job->done = dispatch_semaphore_create(0);
    dispatch_async_f(dispatch_get_main_queue(), job, main_job);
    if (dispatch_semaphore_wait(job->done, dispatch_time(DISPATCH_TIME_NOW, 20LL * NSEC_PER_SEC)) != 0) {
        int expected = 0;
        if (job->state.compare_exchange_strong(expected, 2))
            return "TIMEOUT: the main thread did not pick the job up in 20 s (not draining its queue: loading, or stalled)\n";
        if (dispatch_semaphore_wait(job->done, dispatch_time(DISPATCH_TIME_NOW, 60LL * NSEC_PER_SEC)) != 0)
            return "HUNG: the job started on the main thread and has not returned after 80 s\n" + job->sink.s;
    }
    std::string result = job->sink.s;
    if (!job->on_main) result += "\n(note: the job did not run on the main thread)\n";
    delete job;
    return result;
}

// ---- the game's exit -----------------------------------------------------------------------------------------------
// exit() runs what was registered with atexit last, first. The game's global objects registered their destructors
// when the program started; a handler registered now, in the middle of the game's run, runs before all of them and
// after main has returned. The loader is never unloaded, so the handler is always there to call.
struct ExitZero { void* addr; size_t n; };
static std::vector<ExitZero> g_exit_zero;   // main thread only
static void on_process_exit() {
    for (const ExitZero& z : g_exit_zero) {
        logf("exit: zeroing %zu byte(s) at %p before the game's destructors", z.n, z.addr);
        memset(z.addr, 0, z.n);
    }
}
static void sv_zero_at_exit(void* addr, size_t n) {
    if (!addr || n == 0 || n > 64) return;
    for (const ExitZero& z : g_exit_zero)
        if (z.addr == addr) return;
    if (g_exit_zero.empty()) atexit(on_process_exit);
    g_exit_zero.push_back({addr, n});
}

static Services make_services(const char* arg) {
    return Services{kServicesAbi, g_slide, sv_sym, sv_vtable_name, sv_read, sv_out, arg, g_dir.c_str(), logf, sv_zero_at_exit};
}

// A fresh file name for every load, so dyld never hands back a library it already has.
static void* load_copy(const std::string& src, const char* stem, std::string* loaded_path, std::string* error) {
    static std::atomic<int> counter{0};
    char uniq[1024];
    snprintf(uniq, sizeof uniq, "%s/loaded/%s_%d_%d.dylib", g_dir.c_str(), stem, getpid(), ++counter);
    mkdir((g_dir + "/loaded").c_str(), 0755);
    if (copyfile(src.c_str(), uniq, nullptr, COPYFILE_ALL) != 0) { *error = "cannot copy " + src; return nullptr; }
    void* h = dlopen(uniq, RTLD_NOW | RTLD_LOCAL);
    if (!h) { *error = std::string("dlopen failed: ") + dlerror(); unlink(uniq); return nullptr; }
    *loaded_path = uniq;
    return h;
}

static std::string run_probe(const std::string& name, const std::string& arg, bool on_main) {
    std::string path, error;
    void* h = load_copy(g_dir + "/probes/" + name + ".dylib", name.c_str(), &path, &error);
    if (!h) return error + "\n";
    auto fn = (ProbeFn)dlsym(h, "probe_run");
    std::string result;
    if (!fn) result = "no probe_run in probe " + name + "\n";
    else {
        auto work = [fn, arg](Sink& sink) {
            Services sv = make_services(arg.c_str());
            fn(&sv, &sink);
        };
        if (on_main) result = run_on_main(work);
        else {
            Sink sink;
            std::string why;
            if (!run_guarded([&] { work(sink); }, &why)) sink.s += "\nPROBE " + why + "\n";
            result = sink.s;
        }
    }
    // After a timeout the job may still run later; leave the library loaded in that case.
    if (result.rfind("TIMEOUT", 0) != 0 && result.rfind("HUNG", 0) != 0) { dlclose(h); unlink(path.c_str()); }
    return result;
}

// ---- the core: loaded, ticked and replaced on the main thread only ---------------------------------------------------
struct Core {
    void* handle = nullptr;
    std::string path;
    int (*start)(const Services*) = nullptr;
    void (*tick)() = nullptr;
    void (*stop)() = nullptr;
    void (*command)(const char*, const char*, void*) = nullptr;
    bool started = false;       // ck3a_start returned 0, so the core may have installed things in the game
    bool running = false;       // started and not failed: it is being ticked
    bool stopped = false;       // ck3a_stop ran to its end: nothing of the core is left in the game
};
static Core g_core;
static Services g_core_sv;
static std::atomic<long> g_ticks{0};
static std::atomic<int> g_core_loads{0};
static std::string g_core_state = "not loaded";      // main thread writes; /health reads a copy made on the main thread

// Asks a started core to take everything it installed out of the game (its key filter, its threads). This must
// happen whenever the core stops being ticked, a failed tick included: a key filter left behind by a dead core
// swallows the player's keyboard, and one left behind by an UNLOADED core is a call into freed memory (this crashed
// the game on 2026-11-18, when a core that had thrown in its tick was unloaded without being stopped).
static bool core_stop() {
    if (!g_core.started || g_core.stopped) return true;
    g_core.running = false;
    std::string why;
    if (!run_guarded([] { g_core.stop(); }, &why)) {
        logf("core: stop %s; the library stays loaded", why.c_str());
        return false;
    }
    g_core.stopped = true;
    logf("core: stopped");
    return true;
}

static void core_unload(Sink& out) {
    if (!g_core.handle) return;
    if (core_stop()) {
        dlclose(g_core.handle);
        unlink(g_core.path.c_str());
        out.s += "core unloaded\n";
    } else {
        // Its stop failed, so something of it may still be installed in the game: never unmap it.
        out.s += "core could not be stopped; its library is left loaded\n";
    }
    g_core = Core{};
    g_core_state = "not loaded";
}

static void core_load(Sink& out) {
    core_unload(out);
    std::string error;
    void* h = load_copy(g_dir + "/libck3access_core.dylib", "core", &g_core.path, &error);
    if (!h) { g_core_state = "load failed: " + error; out.s += g_core_state + "\n"; logf("core: %s", g_core_state.c_str()); return; }
    g_core.handle = h;
    g_core.start = (int (*)(const Services*))dlsym(h, "ck3a_start");
    g_core.tick = (void (*)())dlsym(h, "ck3a_tick");
    g_core.stop = (void (*)())dlsym(h, "ck3a_stop");
    g_core.command = (void (*)(const char*, const char*, void*))dlsym(h, "ck3a_command");
    if (!g_core.start || !g_core.tick || !g_core.stop || !g_core.command) {
        g_core_state = "load failed: the library lacks one of ck3a_start, ck3a_tick, ck3a_stop, ck3a_command";
    } else {
        g_core_sv = make_services("");
        int rc = -1;
        std::string why;
        if (!run_guarded([&rc] { rc = g_core.start(&g_core_sv); }, &why)) g_core_state = "start " + why;
        else if (rc != 0) g_core_state = "start returned " + std::to_string(rc);
        else { g_core.started = g_core.running = true; g_core_state = "running, load " + std::to_string(++g_core_loads); }
    }
    out.s += "core " + g_core_state + "\n";
    logf("core: %s", g_core_state.c_str());
}

// ---- a core that fails ---------------------------------------------------------------------------------------------
// A core that failed in its tick is never ticked again: its state is unknown. It is stopped at once, so that nothing
// of it (the key filter above all) stays in the game. Until 2026-11-18 that was the end: the mod was silent until a
// developer reloaded it, which for a blind player is the game going dark with no word of why. Now the loader loads
// the same library afresh a second later. A fresh core keeps nothing of the failed one, reads the screen from the
// game again and says so ("ran into a problem and restarted", then the screen as on any start). A fault that comes
// straight back would make that a loop, so the third failure inside kFailureWindow is the last: one more core is
// loaded only to say that the mod has stopped (it does nothing else), and it stays so until the game is restarted
// or a developer reloads. The two words to the core are environment variables, read in ck3a_start.
static constexpr long kRestartAfterTicks = 60;       // a second
static constexpr long kFailureWindow = 60 * 120;     // two minutes of ticks
static constexpr int kFailuresAllowed = 2;           // restarts inside the window; the next failure gives up
static long g_restart_at_tick = 0;                   // 0 = no restart pending
static std::vector<long> g_failures;                 // the ticks of the recent failures
static bool g_gave_up = false;

static void core_failed(const std::string& why) {
    g_core.running = false;
    while (!g_failures.empty() && g_ticks - g_failures.front() > kFailureWindow) g_failures.erase(g_failures.begin());
    g_failures.push_back(g_ticks);
    g_gave_up = (int)g_failures.size() > kFailuresAllowed;
    g_core_state = "tick " + why + (g_gave_up ? "; GIVING UP after repeated failures" : "; restarting in a second");
    logf("core: %s", g_core_state.c_str());
    core_stop();
    g_restart_at_tick = g_ticks + kRestartAfterTicks;
}

static void core_restart() {
    g_restart_at_tick = 0;
    const std::string failure = g_core_state;
    if (g_gave_up) setenv("CK3ACCESS_GAVE_UP", "1", 1);
    else setenv("CK3ACCESS_RESTARTED", "1", 1);
    Sink sink;
    core_load(sink);
    g_core_state += g_gave_up ? " (only to say that the mod has stopped; last failure: " + failure + ")" : " (restarted after: " + failure + ")";
    logf("core: %s", g_core_state.c_str());
}

// A developer's reload is a fresh start: whatever failed before is not held against the new library.
static void core_reload(Sink& out) {
    g_restart_at_tick = 0;
    g_failures.clear();
    g_gave_up = false;
    unsetenv("CK3ACCESS_GAVE_UP");
    unsetenv("CK3ACCESS_RESTARTED");
    core_load(out);
}

// The tick: a timer on the main queue. The first one loads the core.
static void on_tick(void*) {
    static bool first = true;
    if (first) {
        first = false;
        Sink sink;
        core_load(sink);
    }
    g_ticks++;
    if (g_restart_at_tick && g_ticks >= g_restart_at_tick) core_restart();
    if (!g_core.running) return;
    std::string why;
    if (!run_guarded([] { g_core.tick(); }, &why)) core_failed(why);
}

static void start_ticking() {
    dispatch_source_t timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, 0), 16 * NSEC_PER_MSEC, 2 * NSEC_PER_MSEC);
    dispatch_source_set_event_handler_f(timer, on_tick);
    dispatch_resume(timer);     // never cancelled: it lives as long as the game
}

// ---- the server ----------------------------------------------------------------------------------------------------
static std::string url_decode(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size()) { o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
        else o += s[i] == '+' ? ' ' : s[i];
    }
    return o;
}

static std::string param(const std::string& query, const char* key) {
    std::string k = std::string(key) + "=";
    size_t p = 0;
    while (p < query.size()) {
        size_t e = query.find('&', p);
        if (e == std::string::npos) e = query.size();
        if (query.compare(p, k.size(), k) == 0) return url_decode(query.substr(p + k.size(), e - p - k.size()));
        p = e + 1;
    }
    return "";
}

static std::string handle(const std::string& path, const std::string& query) {
    char b[512];
    if (path == "/health") {
        snprintf(b, sizeof b, "pid %d\nslide %#lx\nindexed %d\nsymbols %zu\nvtables %zu\nmain-thread jobs run %ld\nactivations refused %d\nticks %ld\n", getpid(),
                 (long)g_slide, (int)g_indexed.load(), g_syms.size(), g_vtables.size(), g_main_jobs.load(), g_activations_refused.load(), g_ticks.load());
        return b;       // never touches the main thread: it must answer while the game is loading or stalled
    }
    if (!g_indexed) return "not ready: still indexing symbols\n";
    if (path == "/sym") {
        void* a = sv_sym(param(query, "name").c_str());
        snprintf(b, sizeof b, "%p\n", a);
        return b;
    }
    if (path == "/probe") {
        std::string name = param(query, "name");
        if (name.empty() || name.find('/') != std::string::npos) return "usage: /probe?name=<probe>[&arg=...][&thread=here]\n";
        return run_probe(name, param(query, "arg"), param(query, "thread") != "here");
    }
    if (path == "/reload") return run_on_main([](Sink& sink) { core_reload(sink); });
    if (path == "/core") {
        std::string cmd = param(query, "cmd"), arg = param(query, "arg");
        return run_on_main([cmd, arg](Sink& sink) {
            if (!g_core.running || cmd.empty()) sink.s += "core " + g_core_state + (g_core.started && !g_core.stopped && !g_core.running ? " (NOT stopped)" : "") + "\n";
            if (g_core.running) g_core.command(cmd.empty() ? "status" : cmd.c_str(), arg.c_str(), &sink);
        });
    }
    return "unknown path. /health, /sym?name=<mangled>, /probe?name=<probe>[&arg=...][&thread=here], /core?cmd=<command>[&arg=...], /reload\n";
}

static void* server(void*) {
    pthread_setname_np("ck3access-dev");
    build_index();
    if (g_indexed) start_ticking();
    // The rest is the dev server. A player's game has none: nothing listens, and no probe can be run.
    if (!getenv("CK3ACCESS_DEV")) { logf("server: off (CK3ACCESS_DEV is not set)"); return nullptr; }
    int s = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(8772);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (sockaddr*)&a, sizeof a) != 0 || listen(s, 4) != 0) { logf("server: cannot listen on 8772: %s", strerror(errno)); return nullptr; }
    logf("server: listening on 127.0.0.1:8772");
    for (;;) {
        int c = accept(s, nullptr, nullptr);
        if (c < 0) continue;
        setsockopt(c, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
        char buf[8192];
        ssize_t n = recv(c, buf, sizeof buf - 1, 0);
        if (n > 0) {
            buf[n] = 0;
            std::string target;
            if (char* sp = strchr(buf, ' ')) {
                char* e = strchr(sp + 1, ' ');
                if (e) target.assign(sp + 1, e);
            }
            size_t q = target.find('?');
            // Only a request that says it is the dev client's (see the top of this file).
            const bool ours = strcasestr(buf, "\r\nX-CK3Access: dev\r\n") != nullptr;
            std::string body = ours ? handle(target.substr(0, q), q == std::string::npos ? "" : target.substr(q + 1))
                                    : std::string("refused: this is CK3 Access's dev server, and the request lacks the header `X-CK3Access: dev`\n");
            char head[160];
            int hn = snprintf(head, sizeof head, "HTTP/1.1 %s\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", ours ? "200 OK" : "403 Forbidden", body.size());
            send(c, head, hn, 0);
            send(c, body.data(), body.size(), 0);
        }
        close(c);
    }
}

static void loader_init() {
    Dl_info info;
    if (dladdr((void*)&loader_init, &info) && info.dli_fname) {
        g_dir = info.dli_fname;
        g_dir.erase(g_dir.rfind('/'));
    }
    char exe[4096];
    uint32_t size = sizeof exe;
    _NSGetExecutablePath(exe, &size);
    const char* base = strrchr(exe, '/');
    g_is_game = base && !strcmp(base + 1, "ck3");
    unsetenv("DYLD_INSERT_LIBRARIES");          // children (the crash reporter, anything the game spawns) stay clean
    if (!g_is_game) return;
    logf("---- loaded into pid %d: %s (main thread: %d)", getpid(), exe, pthread_main_np());
    if (getenv("CK3ACCESS_NOFOCUS")) install_nofocus();
    pthread_t t;
    pthread_create(&t, nullptr, server, nullptr);
    pthread_detach(t);
}

// Started from a C++ static object defined LAST in this file, not from __attribute__((constructor)): an attribute
// constructor ran before the dynamic initializers of the globals above, which then wiped what it had stored (seen
// 2026-11-18: the install folder came back empty on the server thread).
static struct Start { Start() { loader_init(); } } g_start;
