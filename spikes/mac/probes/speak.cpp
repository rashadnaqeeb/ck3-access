// Speak one line through Prism from inside the game. Run with &thread=here: Prism is loaded and called from one
// thread that is not the game's (Hades 2 Access's lesson). arg = the text.
// A screen reader that ships its own Prism plugin is supported the way the sibling mods do it: every .dylib in the
// install folder's prism-plugins/ is added to the registry before Prism starts, and a plugin's backend outranks the
// built-in ones. With no plugin Prism falls back to its built-in backends (VoiceOver, then the system voice).
// The Prism context is left alive on purpose (shutting it down at once would cut the speech off); this is a one-off
// test, not how the mod will hold it.
#include "game.h"
#include <algorithm>
#include <dirent.h>
#include <dlfcn.h>
#include <pthread.h>
#include <vector>

struct PrismConfig {              // prism.h 0.18.2
    uint8_t version;
    void* registry;
    void* availability_callback;
    void* availability_userdata;
    uint32_t availability_poll_interval_ms, availability_debounce_samples, availability_backoff_max_ms;
    bool availability_auto_power_manage;
};

extern "C" void probe_run(const Services* sv, void* sink) {
    std::string dir = sv->dir, path = dir + "/libprism.dylib";
    void* h = dlopen(path.c_str(), RTLD_NOW | RTLD_GLOBAL);
    if (!h) { sv->out(sink, "dlopen %s: %s\n", path.c_str(), dlerror()); return; }
    auto config_init = (PrismConfig (*)())dlsym(h, "prism_config_init");
    auto init = (void* (*)(PrismConfig*))dlsym(h, "prism_init");
    auto builder_new = (void* (*)())dlsym(h, "prism_registry_builder_new");
    auto add_library = (int (*)(void*, const char*, int, size_t*))dlsym(h, "prism_registry_builder_add_library");
    auto freeze = (void* (*)(void*))dlsym(h, "prism_registry_freeze");
    auto builder_free = (void (*)(void*))dlsym(h, "prism_registry_builder_free");
    auto release = (void (*)(void*))dlsym(h, "prism_registry_release");
    auto best = (void* (*)(void*))dlsym(h, "prism_registry_acquire_best");
    auto name = (const char* (*)(void*))dlsym(h, "prism_backend_name");
    auto initialize = (int (*)(void*))dlsym(h, "prism_backend_initialize");
    auto output = (int (*)(void*, const char*, bool))dlsym(h, "prism_backend_output");
    if (!config_init || !init || !builder_new || !add_library || !freeze || !builder_free || !release || !best || !name ||
        !initialize || !output) { sv->out(sink, "prism symbols missing\n"); return; }

    std::vector<std::string> plugins;
    if (DIR* d = opendir((dir + "/prism-plugins").c_str())) {
        while (dirent* e = readdir(d)) {
            std::string f = e->d_name;
            if (f.size() > 6 && f.compare(f.size() - 6, 6, ".dylib") == 0) plugins.push_back(dir + "/prism-plugins/" + f);
        }
        closedir(d);
    }
    std::sort(plugins.begin(), plugins.end());
    void* builder = builder_new();
    if (!builder) { sv->out(sink, "prism_registry_builder_new failed\n"); return; }
    for (auto& p : plugins) {        // a plugin whose reader is not installed fails to load and leaves the builder as it was
        size_t count = 0;
        int err = add_library(builder, p.c_str(), -1, &count);
        sv->out(sink, "plugin %s: %s (%zu backend(s), error %d)\n", p.substr(p.rfind('/') + 1).c_str(), err ? "not loaded" : "added", count, err);
    }
    void* registry = freeze(builder);
    builder_free(builder);
    PrismConfig cfg = config_init();
    cfg.registry = registry;
    void* ctx = init(&cfg);
    if (registry) release(registry);
    if (!ctx) { sv->out(sink, "prism_init failed\n"); return; }
    void* backend = best(ctx);
    if (!backend) { sv->out(sink, "no speech backend\n"); return; }
    int e1 = initialize(backend);       // 15 = already initialized, which is fine
    const char* n = name(backend);
    const char* text = *sv->arg ? sv->arg : "C K 3 Access speech test.";
    int e2 = output(backend, text, false);
    sv->out(sink, "main thread %d; %zu plugin file(s); backend '%s'; initialize -> %d; output -> %d; said: %s\n", pthread_main_np(),
            plugins.size(), n ? n : "?", e1, e2, text);
}
