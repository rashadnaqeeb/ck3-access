// Research loader for the Mac build (a spike, not the mod's loader). Injected into ck3 with DYLD_INSERT_LIBRARIES.
// It changes nothing in the game by itself: it indexes the game's own symbol table, opens a loopback text server on
// 127.0.0.1:8772, and runs one-shot probe libraries on the main thread on request (probe.h). No code is patched and
// no function is hooked; the main thread is reached through the main dispatch queue, which the game's event pump
// drains. With CK3ACCESS_MUTE=1 it also asks FMOD for the "no sound" output before the game initializes audio.
#include <arpa/inet.h>
#include <atomic>
#include <copyfile.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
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

#include "probe.h"

static std::string g_dir;
static intptr_t g_slide;
static std::unordered_map<std::string_view, uint64_t> g_syms;       // mangled name -> file address
static std::unordered_map<uintptr_t, const char*> g_vtables;        // live vptr value -> "__ZTV..." name
static std::atomic<bool> g_indexed{false};
static std::atomic<long> g_main_jobs{0};
static bool g_is_game;

static void logf(const char* fmt, ...) {
    FILE* f = fopen((g_dir + "/loader.log").c_str(), "a");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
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

// ---- running a probe under a fault guard -------------------------------------------------------------------------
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
    // not a probe's fault: put the previous handlers back and let the instruction fault again into them
    sigaction(SIGSEGV, &g_old_segv, nullptr);
    sigaction(SIGBUS, &g_old_bus, nullptr);
}

static void run_guarded(ProbeFn fn, const Services* sv, Sink* sink) {
    struct sigaction sa {};
    sa.sa_sigaction = on_fault;
    sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, &g_old_segv);
    sigaction(SIGBUS, &sa, &g_old_bus);
    sigjmp_buf jb;
    if (sigsetjmp(jb, 1) == 0) {
        t_jmp = &jb;
        try {
            fn(sv, sink);
        } catch (...) {
            sink->s += "\nPROBE THREW a C++ exception\n";
        }
    } else {
        char b[128];
        snprintf(b, sizeof b, "\nPROBE FAULTED: signal %d at address %p\n", t_fault_sig, t_fault_addr);
        sink->s += b;
    }
    t_jmp = nullptr;
    sigaction(SIGSEGV, &g_old_segv, nullptr);
    sigaction(SIGBUS, &g_old_bus, nullptr);
}

struct Job {
    ProbeFn fn;
    Services sv;
    Sink sink;
    std::string arg;
    dispatch_semaphore_t done;
    std::atomic<int> state{0};      // 0 queued, 1 picked up by the main thread, 2 given up on before it started
    bool on_main = false;
};

static void main_job(void* p) {
    Job* job = (Job*)p;
    int expected = 0;
    if (!job->state.compare_exchange_strong(expected, 1)) { delete job; return; }   // abandoned: never run it late
    job->on_main = pthread_main_np() != 0;
    run_guarded(job->fn, &job->sv, &job->sink);
    g_main_jobs++;
    dispatch_semaphore_signal(job->done);
}

static std::string run_probe(const std::string& name, const std::string& arg, bool on_main) {
    static int counter = 0;
    std::string src = g_dir + "/probes/" + name + ".dylib";
    char uniq[1024];
    snprintf(uniq, sizeof uniq, "%s/loaded/%s_%d_%d.dylib", g_dir.c_str(), name.c_str(), getpid(), ++counter);
    mkdir((g_dir + "/loaded").c_str(), 0755);
    if (copyfile(src.c_str(), uniq, nullptr, COPYFILE_ALL) != 0) return "cannot copy " + src + "\n";
    void* h = dlopen(uniq, RTLD_NOW | RTLD_LOCAL);       // a fresh name each time, so dyld never hands back an old load
    if (!h) return std::string("dlopen failed: ") + dlerror() + "\n";
    auto fn = (ProbeFn)dlsym(h, "probe_run");
    if (!fn) { dlclose(h); return "no probe_run in " + src + "\n"; }
    Job* job = new Job;
    job->fn = fn;
    job->arg = arg;
    job->sv = Services{1, g_slide, sv_sym, sv_vtable_name, sv_read, sv_out, job->arg.c_str(), g_dir.c_str()};
    std::string result;
    if (!on_main) {
        run_guarded(fn, &job->sv, &job->sink);
        result = job->sink.s;
        delete job;
        dlclose(h);
        unlink(uniq);
        return result;
    }
    job->done = dispatch_semaphore_create(0);
    dispatch_async_f(dispatch_get_main_queue(), job, main_job);
    if (dispatch_semaphore_wait(job->done, dispatch_time(DISPATCH_TIME_NOW, 20LL * NSEC_PER_SEC)) != 0) {
        int expected = 0;
        if (job->state.compare_exchange_strong(expected, 2))
            return "TIMEOUT: the main thread did not pick the job up in 20 s (not draining its queue: loading, or stalled)\n";
        if (dispatch_semaphore_wait(job->done, dispatch_time(DISPATCH_TIME_NOW, 60LL * NSEC_PER_SEC)) != 0)
            return "HUNG: the probe started on the main thread and has not returned after 80 s\n" + job->sink.s;
    }
    result = job->sink.s;
    if (!job->on_main) result += "\n(note: the job did not run on the main thread)\n";
    delete job;
    dlclose(h);
    unlink(uniq);
    return result;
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
        snprintf(b, sizeof b, "pid %d\nslide %#lx\nindexed %d\nsymbols %zu\nvtables %zu\nmain-thread jobs run %ld\nactivations refused %d\n", getpid(),
                 (long)g_slide, (int)g_indexed.load(), g_syms.size(), g_vtables.size(), g_main_jobs.load(), g_activations_refused.load());
        return b;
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
    return "unknown path. /health, /sym?name=<mangled>, /probe?name=<probe>[&arg=...][&thread=here]\n";
}

static void* server(void*) {
    pthread_setname_np("ck3access-dev");
    build_index();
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
            std::string body = handle(target.substr(0, q), q == std::string::npos ? "" : target.substr(q + 1));
            char head[160];
            int hn = snprintf(head, sizeof head, "HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", body.size());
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
