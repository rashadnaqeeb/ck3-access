// Speak one line through Prism from inside the game. Run with &thread=here: Prism is loaded and called from one
// thread that is not the game's (Hades 2 Access's lesson). arg = the text. The Prism context is left alive on purpose
// (shutting it down at once would cut the speech off); this is a one-off test, not how the mod will hold it.
#include "game.h"
#include <dlfcn.h>
#include <pthread.h>

struct PrismConfig {              // prism.h 0.18.2
    uint8_t version;
    void* registry;
    void* availability_callback;
    void* availability_userdata;
    uint32_t availability_poll_interval_ms, availability_debounce_samples, availability_backoff_max_ms;
    bool availability_auto_power_manage;
};

extern "C" void probe_run(const Services* sv, void* sink) {
    std::string path = std::string(sv->dir) + "/libprism.dylib";
    void* h = dlopen(path.c_str(), RTLD_NOW | RTLD_GLOBAL);
    if (!h) { sv->out(sink, "dlopen %s: %s\n", path.c_str(), dlerror()); return; }
    auto config_init = (PrismConfig (*)())dlsym(h, "prism_config_init");
    auto init = (void* (*)(PrismConfig*))dlsym(h, "prism_init");
    auto best = (void* (*)(void*))dlsym(h, "prism_registry_acquire_best");
    auto name = (const char* (*)(void*))dlsym(h, "prism_backend_name");
    auto initialize = (int (*)(void*))dlsym(h, "prism_backend_initialize");
    auto output = (int (*)(void*, const char*, bool))dlsym(h, "prism_backend_output");
    if (!config_init || !init || !best || !name || !initialize || !output) { sv->out(sink, "prism symbols missing\n"); return; }
    PrismConfig cfg = config_init();
    void* ctx = init(&cfg);
    if (!ctx) { sv->out(sink, "prism_init failed\n"); return; }
    void* backend = best(ctx);
    if (!backend) { sv->out(sink, "no speech backend\n"); return; }
    int e1 = initialize(backend);
    const char* n = name(backend);
    const char* text = *sv->arg ? sv->arg : "C K 3 Access speech test.";
    int e2 = output(backend, text, false);
    sv->out(sink, "main thread %d; backend '%s'; initialize -> %d; output -> %d; said: %s\n", pthread_main_np(), n ? n : "?", e1, e2, text);
}
