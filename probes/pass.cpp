// Hands key presses straight to the game, past the mod's keyboard filter (research: game shortcuts the mod does
// not pass yet, such as the map's zoom).
//   /probe?name=pass&arg=pageup:5      five presses of Page Up (the game's zoom_out); pagedown, home, or a scancode
//   /probe?name=pass&arg=pageup:down   only the press (the key stays held in the game); :up only the release
// SDL runs the event filter when an event is pushed, so the filter is set aside for exactly the pushes and put back
// before returning; all on the main thread, where the game also pumps its events.
#include "game.h"
#include <cstdio>

namespace {
struct KeyEvent {                 // SDL_KeyboardEvent, SDL 2.x (as in sdl.cpp)
    uint32_t type, timestamp, windowID;
    uint8_t state, repeat, pad2, pad3;
    int32_t scancode, sym;
    uint16_t mod;
    uint32_t unused;
    uint8_t rest[24];
};
typedef int (*Filter)(void* userdata, void* event);
}  // namespace

extern "C" void probe_run(const Services* sv, void* sink) {
    auto get_filter = (int (*)(Filter*, void**))sv->sym("_SDL_GetEventFilter");
    auto set_filter = (void (*)(Filter, void*))sv->sym("_SDL_SetEventFilter");
    auto push = (int (*)(void*))sv->sym("_SDL_PushEvent");
    auto ticks = (uint32_t (*)())sv->sym("_SDL_GetTicks");
    auto kb_focus = (void* (*)())sv->sym("_SDL_GetKeyboardFocus");
    auto window_id = (uint32_t (*)(void*))sv->sym("_SDL_GetWindowID");
    void* focus = kb_focus ? kb_focus() : nullptr;
    uint32_t wid = focus && window_id ? window_id(focus) : 0;
    if (!get_filter || !set_filter || !push || !ticks) { sv->out(sink, "SDL symbols missing\n"); return; }
    std::string arg = sv->arg;
    int count = 1;
    bool only_down = false, only_up = false;
    size_t colon = arg.find(':');
    if (colon != std::string::npos) {
        std::string tail = arg.substr(colon + 1);
        only_down = tail == "down";
        only_up = tail == "up";
        if (!only_down && !only_up) count = atoi(tail.c_str());
        arg = arg.substr(0, colon);
    }
    int sc = arg == "pageup" ? 75 : arg == "pagedown" ? 78 : arg == "home" ? 74 : atoi(arg.c_str());
    if (sc <= 0 || count < 1 || count > 50) { sv->out(sink, "arg=pageup|pagedown|home|SCANCODE[:COUNT]\n"); return; }
    Filter old = nullptr;
    void* old_ud = nullptr;
    get_filter(&old, &old_ud);
    set_filter(nullptr, nullptr);
    int ok = 0;
    for (int i = 0; i < count; ++i) {
        KeyEvent down{}, up{};
        down.type = 0x300; up.type = 0x301;
        down.timestamp = up.timestamp = ticks();
        down.windowID = up.windowID = wid;
        down.state = 1;
        down.scancode = up.scancode = sc;
        down.sym = up.sym = sc | (1 << 30);
        if (!only_up) ok += push(&down) == 1;
        if (!only_down) ok += push(&up) == 1;
    }
    set_filter(old, old_ud);
    sv->out(sink, "pushed scancode %d x%d to window %u (%d events queued); the filter is back\n", sc, count, wid, ok);
}
