// Can SDL's event filter drop one key and pass the rest? Everything happens inside this one call, with synthetic
// events pushed through SDL_PushEvent (which runs the filter exactly as a real key press does), and the previous
// filter is put back before returning. The keys used are F14 (dropped) and F15 (passed): the game binds neither.
// With arg=esc it instead pushes one Escape press and release with no filter, to see whether a pushed key acts in
// the game (open a window first, then check that it closed).
#include "game.h"

struct KeyEvent {                 // SDL_KeyboardEvent, SDL 2.x
    uint32_t type, timestamp, windowID;
    uint8_t state, repeat, pad2, pad3;
    int32_t scancode, sym;
    uint16_t mod;
    uint32_t unused;
    uint8_t rest[24];             // SDL_Event is a 56-byte union
};
typedef int (*Filter)(void* userdata, void* event);

static int g_seen, g_dropped;
static int drop_f14(void*, void* event) {
    auto* e = (KeyEvent*)event;
    g_seen++;
    if ((e->type == 0x300 || e->type == 0x301) && e->scancode == 105) { g_dropped++; return 0; }
    return 1;
}

static KeyEvent key(uint32_t type, int scancode, uint32_t ticks, uint32_t window) {
    KeyEvent e{};
    e.type = type;
    e.timestamp = ticks;
    e.windowID = window;
    e.state = type == 0x300;
    e.scancode = scancode;
    e.sym = scancode | (1 << 30);
    return e;
}

extern "C" void probe_run(const Services* sv, void* sink) {
    auto get_filter = (int (*)(Filter*, void**))sv->sym("_SDL_GetEventFilter");
    auto set_filter = (void (*)(Filter, void*))sv->sym("_SDL_SetEventFilter");
    auto push = (int (*)(void*))sv->sym("_SDL_PushEvent");
    auto ticks = (uint32_t (*)())sv->sym("_SDL_GetTicks");
    auto kb_focus = (void* (*)())sv->sym("_SDL_GetKeyboardFocus");
    auto mouse_focus = (void* (*)())sv->sym("_SDL_GetMouseFocus");
    auto window_id = (uint32_t (*)(void*))sv->sym("_SDL_GetWindowID");
    if (!get_filter || !set_filter || !push || !ticks) { sv->out(sink, "SDL symbols missing\n"); return; }
    Filter old = nullptr;
    void* old_ud = nullptr;
    int had = get_filter(&old, &old_ud);
    sv->out(sink, "the game's own event filter: %s (%p)\n", had ? "YES" : "none", (void*)old);
    if (!strcmp(sv->arg, "esc")) {
        KeyEvent down = key(0x300, 41, ticks(), 0), up = key(0x301, 41, ticks(), 0);
        down.sym = up.sym = 27;
        int r1 = push(&down), r2 = push(&up);
        sv->out(sink, "pushed Escape down/up -> %d %d\n", r1, r2);
        return;
    }
    void* kf = kb_focus ? kb_focus() : nullptr;
    void* mf = mouse_focus ? mouse_focus() : nullptr;
    sv->out(sink, "SDL keyboard focus window %p, mouse focus window %p\n", kf, mf);
    uint32_t wid = kf && window_id ? window_id(kf) : 0;
    g_seen = g_dropped = 0;
    set_filter(drop_f14, nullptr);
    KeyEvent a = key(0x300, 105, ticks(), wid), b = key(0x301, 105, ticks(), wid);
    KeyEvent c = key(0x300, 106, ticks(), wid), d = key(0x301, 106, ticks(), wid);
    int ra = push(&a), rb = push(&b), rc = push(&c), rd2 = push(&d);
    set_filter(old, old_ud);
    sv->out(sink, "pushed F14 down/up -> %d %d (0 = dropped by the filter), F15 down/up -> %d %d (1 = queued)\n", ra, rb, rc, rd2);
    sv->out(sink, "filter saw %d events, dropped %d; previous filter restored\n", g_seen, g_dropped);
}
