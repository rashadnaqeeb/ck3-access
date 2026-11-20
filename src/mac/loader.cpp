// The Mac loader's platform part (src/loader/loader.h; the core's life, the restart of a failed core and the dev
// server are src/loader/shared.cpp). Injected into ck3 with DYLD_INSERT_LIBRARIES; stays for the whole run of the
// game. It indexes the game's own symbol table and reaches the main thread through the main dispatch queue, which
// the game's event pump drains between frames: no code is patched and no function is hooked.
//
// With CK3ACCESS_MUTE=1 it asks FMOD for the "no sound" output before the game initializes audio; with
// CK3ACCESS_NOFOCUS=1 it refuses the app's self-activation.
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
#include <sys/ucontext.h>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <unordered_map>

#include "loader/loader.h"

using loader::Sink;

static std::string& g_dir = loader::dir();
static intptr_t g_slide;
static std::unordered_map<std::string_view, uint64_t> g_syms;       // mangled name -> file address
static std::unordered_map<uintptr_t, const char*> g_vtables;        // live vptr value -> "__ZTV..." name
static std::atomic<long> g_main_jobs{0};
static bool g_is_game;

void loader::log(const char* fmt, ...) {
    FILE* f = fopen((g_dir + "/loader.log").c_str(), "a");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}
#define logf loader::log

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
    loader::set_indexed(true);
}

void* loader::sym(const char* mangled) {
    auto it = g_syms.find(std::string_view(mangled));
    return it == g_syms.end() ? nullptr : (void*)(uintptr_t)(it->second + g_slide);
}

bool loader::read(const void* addr, void* out, size_t n) {
    mach_vm_size_t got = 0;
    return mach_vm_read_overwrite(mach_task_self(), (mach_vm_address_t)addr, n, (mach_vm_address_t)out, &got) == KERN_SUCCESS && got == n;
}

const char* loader::vtable_name(const void* object) {
    uintptr_t vptr = 0;
    if (!loader::read(object, &vptr, sizeof vptr)) return nullptr;
    auto it = g_vtables.find(vptr);
    return it == g_vtables.end() ? nullptr : it->second;
}

// ---- running our code under a fault guard --------------------------------------------------------------------------
// A bad pointer in a probe or in the core must not take the game down with the player's session: SIGSEGV and SIGBUS
// raised while guarded code runs come back here as a failed call. (Jumping out of a signal handler skips C++
// destructors on the way; what leaks is the faulting call's own, once.)
static thread_local sigjmp_buf* t_jmp;
static thread_local void* t_fault_addr;
static thread_local int t_fault_sig;
static thread_local uintptr_t t_fault_pc, t_fault_lr;   // where it faulted, and the return address there
static struct sigaction g_old_segv, g_old_bus;

static void on_fault(int sig, siginfo_t* si, void* context) {
    if (t_jmp) {
        t_fault_addr = si->si_addr;
        t_fault_sig = sig;
        const ucontext_t* uc = static_cast<const ucontext_t*>(context);
        t_fault_pc = uc && uc->uc_mcontext ? static_cast<uintptr_t>(uc->uc_mcontext->__ss.__pc) : 0;
        t_fault_lr = uc && uc->uc_mcontext ? static_cast<uintptr_t>(uc->uc_mcontext->__ss.__lr) : 0;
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

bool loader::run_guarded(const std::function<void()>& work, std::string* why) {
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
        // The code addresses as the game's file has them (minus the slide), for `tools/disasm.py 0x...`; an address
        // outside the game (the mod's, the system's) comes out as it is.
        char b[256];
        snprintf(b, sizeof b, "FAULTED: signal %d at address %p (pc %#lx, return address %#lx, as file addresses)",
                 t_fault_sig, t_fault_addr, (unsigned long)(t_fault_pc - loader::slide()),
                 (unsigned long)(t_fault_lr - loader::slide()));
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
    if (!loader::run_guarded([job] { job->work(job->sink); }, &why)) job->sink.s += "\n" + why + "\n";
    g_main_jobs++;
    dispatch_semaphore_signal(job->done);
}

// Runs work on the game's main thread, between frames, and returns what it wrote.
std::string loader::run_on_main(std::function<void(Sink&)> work) {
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
void loader::zero_at_exit(void* addr, size_t n, void*) {
    if (!addr || n == 0 || n > 64) return;
    for (const ExitZero& z : g_exit_zero)
        if (z.addr == addr) return;
    if (g_exit_zero.empty()) atexit(on_process_exit);
    g_exit_zero.push_back({addr, n});
}

// A fresh file name for every load, so dyld never hands back a library it already has.
void* loader::load_copy(const std::string& src, const char* stem, std::string* loaded_path, std::string* error) {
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

void* loader::library_symbol(void* library, const char* name) { return dlsym(library, name); }
void loader::unload(void* library, const std::string& loaded_path) {
    dlclose(library);
    unlink(loaded_path.c_str());
}
void loader::set_env(const char* name, const char* value) {
    if (value) setenv(name, value, 1);
    else unsetenv(name);
}
intptr_t loader::slide() { return g_slide; }
const char* const loader::kLibraryExtension = ".dylib";
const char* const loader::kCoreLibrary = "libck3access_core.dylib";
std::string loader::health() {
    char b[256];
    snprintf(b, sizeof b, "pid %d\nsymbols %zu\nvtables %zu\nmain-thread jobs run %ld\nactivations refused %d\n", getpid(), g_syms.size(),
             g_vtables.size(), g_main_jobs.load(), g_activations_refused.load());
    return b;
}

// The tick: a timer on the main queue.
static void start_ticking() {
    dispatch_source_t timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, 0), 16 * NSEC_PER_MSEC, 2 * NSEC_PER_MSEC);
    dispatch_source_set_event_handler_f(timer, [](void*) { loader::tick(); });
    dispatch_resume(timer);     // never cancelled: it lives as long as the game
}

static void* server(void*) {
    pthread_setname_np("ck3access-dev");
    build_index();
    if (loader::indexed()) start_ticking();
    loader::serve();
    return nullptr;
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
