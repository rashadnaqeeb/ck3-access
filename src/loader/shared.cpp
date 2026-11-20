// The loader's shared part (loader.h): the core's life, probes, and the dev server. Nothing here knows which
// platform it is on, apart from the two spellings of a socket.
//
// A core that fails in its tick (a fault, or something thrown) is stopped and, a second later, loaded afresh: the
// player hears one line and the screen again. Three failures inside two minutes and the loader gives up, with one
// last spoken line. See "a core that fails".
//
// Dev facilities, ONLY with CK3ACCESS_DEV=1 in the game's environment (tools/mac/run.sh and tools/win/run.ps1 set
// it; a player's game has none of this): a loopback text server on 127.0.0.1:8772 (/health, /sym, /probe, /core,
// /reload) and one-shot probe libraries. Every request must carry the header `X-CK3Access: dev`: the server can
// press keys in the game, and a web page open in a browser can make the browser send a plain request to a loopback
// port, but not one with a header of its own.
#include "loader/loader.h"

#include <atomic>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET Socket;
static void close_socket(Socket s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int Socket;
static void close_socket(Socket s) { close(s); }
#endif

namespace loader {
namespace {

std::string g_dir;
std::atomic<bool> g_indexed{false};
std::atomic<long> g_ticks{0};

void out(void* sink, const char* fmt, ...) {
    char buf[8192];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > 0) static_cast<Sink*>(sink)->s.append(buf, (size_t)n < sizeof buf ? (size_t)n : sizeof buf - 1);
}

void log_line(const char* fmt, ...) {   // Services::log: the platform's log, through a plain function pointer
    char buf[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    log("%s", buf);
}

bool guarded(void (*work)(void* ctx), void* ctx, char* why, size_t why_size) {   // Services::guarded
    std::string reason;
    const bool ok = run_guarded([work, ctx] { work(ctx); }, &reason);
    if (!ok && why && why_size) snprintf(why, why_size, "%s", reason.c_str());
    return ok;
}

Services make_services(const char* arg) {
    return Services{kServicesAbi, slide(), sym, vtable_name, read, out, arg, g_dir.c_str(), log_line, zero_at_exit,
                    guarded};
}

std::string run_probe(const std::string& name, const std::string& arg, bool on_main) {
    std::string path, error;
    void* h = load_copy(g_dir + "/probes/" + name + kLibraryExtension, name.c_str(), &path, &error);
    if (!h) return error + "\n";
    auto fn = (ProbeFn)library_symbol(h, "probe_run");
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
    if (result.rfind("TIMEOUT", 0) != 0 && result.rfind("HUNG", 0) != 0) unload(h, path);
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
Core g_core;
Services g_core_sv;
std::atomic<int> g_core_loads{0};
std::string g_core_state = "not loaded";      // main thread writes; /core reads it on the main thread

// Asks a started core to take everything it installed out of the game (its key filter, its threads). This must
// happen whenever the core stops being ticked, a failed tick included: a key filter left behind by a dead core
// swallows the player's keyboard, and one left behind by an UNLOADED core is a call into freed memory (this crashed
// the game on 2026-11-18, when a core that had thrown in its tick was unloaded without being stopped).
bool core_stop() {
    if (!g_core.started || g_core.stopped) return true;
    g_core.running = false;
    std::string why;
    if (!run_guarded([] { g_core.stop(); }, &why)) {
        log("core: stop %s; the library stays loaded", why.c_str());
        return false;
    }
    g_core.stopped = true;
    log("core: stopped");
    return true;
}

void core_unload(Sink& out_sink) {
    if (!g_core.handle) return;
    if (core_stop()) {
        unload(g_core.handle, g_core.path);
        out_sink.s += "core unloaded\n";
    } else {
        // Its stop failed, so something of it may still be installed in the game: never unmap it.
        out_sink.s += "core could not be stopped; its library is left loaded\n";
    }
    g_core = Core{};
    g_core_state = "not loaded";
}

void core_load(Sink& out_sink) {
    core_unload(out_sink);
    std::string error;
    void* h = load_copy(g_dir + "/" + kCoreLibrary, "core", &g_core.path, &error);
    if (!h) { g_core_state = "load failed: " + error; out_sink.s += g_core_state + "\n"; log("core: %s", g_core_state.c_str()); return; }
    g_core.handle = h;
    g_core.start = (int (*)(const Services*))library_symbol(h, "ck3a_start");
    g_core.tick = (void (*)())library_symbol(h, "ck3a_tick");
    g_core.stop = (void (*)())library_symbol(h, "ck3a_stop");
    g_core.command = (void (*)(const char*, const char*, void*))library_symbol(h, "ck3a_command");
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
    out_sink.s += "core " + g_core_state + "\n";
    log("core: %s", g_core_state.c_str());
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
constexpr long kRestartAfterTicks = 60;       // a second
constexpr long kFailureWindow = 60 * 120;     // two minutes of ticks
constexpr int kFailuresAllowed = 2;           // restarts inside the window; the next failure gives up
long g_restart_at_tick = 0;                   // 0 = no restart pending
std::vector<long> g_failures;                 // the ticks of the recent failures
bool g_gave_up = false;

void core_failed(const std::string& why) {
    g_core.running = false;
    while (!g_failures.empty() && g_ticks - g_failures.front() > kFailureWindow) g_failures.erase(g_failures.begin());
    g_failures.push_back(g_ticks);
    g_gave_up = (int)g_failures.size() > kFailuresAllowed;
    g_core_state = "tick " + why + (g_gave_up ? "; GIVING UP after repeated failures" : "; restarting in a second");
    log("core: %s", g_core_state.c_str());
    core_stop();
    g_restart_at_tick = g_ticks + kRestartAfterTicks;
}

void core_restart() {
    g_restart_at_tick = 0;
    const std::string failure = g_core_state;
    set_env(g_gave_up ? "CK3ACCESS_GAVE_UP" : "CK3ACCESS_RESTARTED", "1");
    Sink sink;
    core_load(sink);
    g_core_state += g_gave_up ? " (only to say that the mod has stopped; last failure: " + failure + ")" : " (restarted after: " + failure + ")";
    log("core: %s", g_core_state.c_str());
}

// A developer's reload is a fresh start: whatever failed before is not held against the new library.
void core_reload(Sink& out_sink) {
    g_restart_at_tick = 0;
    g_failures.clear();
    g_gave_up = false;
    set_env("CK3ACCESS_GAVE_UP", nullptr);
    set_env("CK3ACCESS_RESTARTED", nullptr);
    core_load(out_sink);
}

// ---- the server ----------------------------------------------------------------------------------------------------
std::string url_decode(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size()) { o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
        else o += s[i] == '+' ? ' ' : s[i];
    }
    return o;
}

std::string param(const std::string& query, const char* key) {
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

std::string handle(const std::string& path, const std::string& query) {
    char b[512];
    if (path == "/health") {
        // never touches the main thread: it must answer while the game is loading or stalled
        snprintf(b, sizeof b, "slide %#llx\nindexed %d\nticks %ld\n", (unsigned long long)slide(), (int)g_indexed.load(), g_ticks.load());
        return health() + b;
    }
    if (!g_indexed) return "not ready: still indexing the game's names\n";
    if (path == "/sym") {
        void* a = sym(param(query, "name").c_str());
        snprintf(b, sizeof b, "%p\n", a);
        return b;
    }
    if (path == "/probe") {
        std::string name = param(query, "name");
        if (name.empty() || name.find('/') != std::string::npos || name.find('\\') != std::string::npos)
            return "usage: /probe?name=<probe>[&arg=...][&thread=here]\n";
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

// Whether the request's headers carry `X-CK3Access: dev` (names of headers are in any case).
bool has_dev_header(const char* request) {
    static const char kWanted[] = "\r\nx-ck3access: dev\r\n";
    const size_t n = sizeof kWanted - 1;
    for (const char* p = request; *p; p++) {
        size_t i = 0;
        while (i < n && p[i] && std::tolower((unsigned char)p[i]) == kWanted[i]) i++;
        if (i == n) return true;
    }
    return false;
}

}  // namespace

std::string& dir() { return g_dir; }
void set_indexed(bool indexed_now) { g_indexed = indexed_now; }
bool indexed() { return g_indexed; }
long ticks() { return g_ticks; }

void tick() {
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

void serve() {
    // A player's game has none of this: nothing listens, and no probe can be run.
    const char* dev = getenv("CK3ACCESS_DEV");
    if (!dev || !*dev) { log("server: off (CK3ACCESS_DEV is not set)"); return; }
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { log("server: WSAStartup failed"); return; }
#endif
    Socket s = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(8772);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (sockaddr*)&a, sizeof a) != 0 || listen(s, 4) != 0) { log("server: cannot listen on 8772"); return; }
    log("server: listening on 127.0.0.1:8772");
    for (;;) {
        Socket c = accept(s, nullptr, nullptr);
#ifdef _WIN32
        if (c == INVALID_SOCKET) continue;
#else
        if (c < 0) continue;
        setsockopt(c, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
        char buf[8192];
        const auto n = recv(c, buf, sizeof buf - 1, 0);
        if (n > 0) {
            buf[n] = 0;
            std::string target;
            if (char* sp = strchr(buf, ' ')) {
                char* e = strchr(sp + 1, ' ');
                if (e) target.assign(sp + 1, e);
            }
            size_t q = target.find('?');
            // Only a request that says it is the dev client's (see the top of this file).
            const bool ours = has_dev_header(buf);
            std::string body;
            if (!ours) body = "refused: this is CK3 Access's dev server, and the request lacks the header `X-CK3Access: dev`\n";
            else {
                // A request may carry `id=<anything>`: the same id again is answered with what was answered before
                // and nothing is run a second time. For a client whose transport can lose the answer (the dev
                // client reaching a VM through prlctl, which fails now and then AFTER the request went out): it
                // retries with the same id, and a key is not pressed twice.
                static std::string last_id, last_body;
                const std::string query = q == std::string::npos ? "" : target.substr(q + 1);
                const std::string id = param(query, "id");
                if (!id.empty() && id == last_id) body = last_body;
                else {
                    body = handle(target.substr(0, q), query);
                    last_id = id;
                    last_body = body;
                }
            }
            char head[160];
            int hn = snprintf(head, sizeof head, "HTTP/1.1 %s\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", ours ? "200 OK" : "403 Forbidden", body.size());
            send(c, head, hn, 0);
            send(c, body.data(), (int)body.size(), 0);
        }
        close_socket(c);
    }
}

}  // namespace loader
