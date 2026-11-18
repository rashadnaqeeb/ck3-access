// First probe: are we in, on which thread, and do names resolve? With arg=fault it reads a null pointer on purpose,
// to prove the fault guard before anything depends on it.
#include "probe.h"
#include <pthread.h>
#include <cstring>

extern "C" void probe_run(const Services* sv, void* sink) {
    sv->out(sink, "hello from the probe: main thread %d, slide %#lx\n", pthread_main_np(), (long)sv->slide);
    const char* names[] = {"__ZN8PdxTools13GetGuiContextEv", "__ZN12CApplication14AccessInstanceEv",
                           "__ZNK17CPdxGuiTextWidget7GetTextEv", "__ZTV13CPdxGuiWidget", "_SDL_SetEventFilter"};
    for (const char* n : names) sv->out(sink, "  %s -> %p\n", n, sv->sym(n));
    if (!strcmp(sv->arg, "fault")) {
        sv->out(sink, "reading address 8 on purpose...\n");
        volatile int* p = (int*)8;
        sv->out(sink, "value %d (should never print)\n", *p);
    }
}
