// Activate a button the way a left click does, without a mouse: CPdxGuiButtonBase::OnClick(SKeyModifiers const&),
// which plays the click animation, runs the button's onclick callbacks and its click sound. OnClick itself does not
// check the disabled flag, so this does. arg = the widget name, or "name@ancestor" to require a named ancestor, or
// "text=Label" to pick the button that contains a text widget with exactly that text.
// Prefix the arg with "full:" to deliver a left mouse press and release to the button's own virtual handlers
// (MouseButtonPressEvent, MouseButtonReleaseEvent) instead: a button holds three sets of callbacks (on press, on
// release, on click) and OnClick alone runs only the third. The handlers read just two fields of the event, the
// button (+0x20: 2 left, 4 right) and the key modifiers (+0x24), and set its handled byte (+0x10)
// [CPdxGuiButtonBase::MouseButtonReleaseEvent, SuppressClick].
// THIS CALLS ENGINE CODE AND CHANGES GAME STATE.
#include "game.h"
using namespace game;

static const void* g_ti_widget;
static const void* g_ti_text;
static const void* g_ti_button;
static void* g_found;
static std::string g_name, g_ancestor, g_text;

static bool has_text(const Services* sv, void* w, int depth) {
    if (class_of(sv, w) == "?" || depth > 8) return false;
    if (__dynamic_cast(w, g_ti_widget, g_ti_text, 0)) {
        auto get_text = (const void* (*)(const void*))vslot(sv, w, kSlotGetText);
        if (get_text && str(sv, get_text(w), 200) == g_text) return true;
    }
    void** kids = nullptr;
    int n = 0;
    rd(sv, w, kWidgetChildren, &kids);
    rd(sv, w, kWidgetChildCount, &n);
    for (int i = 0; i < n && n < 500; i++) {
        void* k = nullptr;
        if (sv->read(kids + i, &k, sizeof k) && k && has_text(sv, k, depth + 1)) return true;
    }
    return false;
}

static void walk(const Services* sv, void* w, int depth, bool under) {
    uint16_t flags = 0;
    rd(sv, w, kWidgetFlags, &flags);
    if (g_found || (flags & 0x8) || class_of(sv, w) == "?" || depth > 60) return;
    std::string name = str(sv, (char*)w + kWidgetName);
    if (!g_ancestor.empty() && name == g_ancestor) under = true;
    if ((g_ancestor.empty() || under) && __dynamic_cast(w, g_ti_widget, g_ti_button, 0)) {
        if (!g_text.empty() ? has_text(sv, w, 0) : name == g_name) { g_found = w; return; }
    }
    void** kids = nullptr;
    int n = 0;
    rd(sv, w, kWidgetChildren, &kids);
    rd(sv, w, kWidgetChildCount, &n);
    for (int i = 0; i < n && n < 5000; i++) {
        void* k = nullptr;
        if (sv->read(kids + i, &k, sizeof k) && k) walk(sv, k, depth + 1, under);
    }
}

extern "C" void probe_run(const Services* sv, void* sink) {
    g_found = nullptr;
    g_name = sv->arg;
    bool full = g_name.rfind("full:", 0) == 0;
    if (full) g_name = g_name.substr(5);
    g_ancestor = g_text = "";
    if (g_name.rfind("text=", 0) == 0) { g_text = g_name.substr(5); g_name = ""; }
    size_t at = g_name.find('@');
    if (at != std::string::npos) { g_ancestor = g_name.substr(at + 1); g_name = g_name.substr(0, at); }
    size_t at2 = g_text.find('@');
    if (at2 != std::string::npos) { g_ancestor = g_text.substr(at2 + 1); g_text = g_text.substr(0, at2); }
    g_ti_widget = sv->sym("__ZTI13CPdxGuiWidget");
    g_ti_text = sv->sym("__ZTI17CPdxGuiTextWidget");
    g_ti_button = sv->sym("__ZTI17CPdxGuiButtonBase");
    auto on_click = (void (*)(void*, const uint32_t*))sv->sym("__ZN17CPdxGuiButtonBase7OnClickERK13SKeyModifiers");
    void* ctx = gui_context(sv);
    void* root = nullptr;
    if (!ctx || !on_click || !g_ti_button || !rd(sv, ctx, kContextRoot, &root) || !root) { sv->out(sink, "missing symbols or context\n"); return; }
    walk(sv, root, 0, false);
    if (!g_found) { sv->out(sink, "no visible button matches '%s'\n", sv->arg); return; }
    uint16_t flags = 0;
    rd(sv, g_found, kWidgetFlags, &flags);
    sv->out(sink, "found %s '%s' at %p, flags %#x\n", class_of(sv, g_found).c_str(), str(sv, (char*)g_found + kWidgetName).c_str(), g_found, flags);
    if (flags & 0x2) { sv->out(sink, "it is disabled: not clicking\n"); return; }
    if (full) {
        void* vt = sv->sym("__ZTV17CPdxGuiMouseEvent");
        auto press = (void (*)(void*, void*))vslot(sv, g_found, 33);      // MouseButtonPressEvent
        auto release = (void (*)(void*, void*))vslot(sv, g_found, 34);    // MouseButtonReleaseEvent
        if (!vt || !press || !release) { sv->out(sink, "missing mouse event vtable or slots\n"); return; }
        alignas(16) unsigned char ev[0x80] = {};
        void* vptr = (char*)vt + 16;
        memcpy(ev, &vptr, 8);
        uint32_t left = 2;
        memcpy(ev + 0x20, &left, 4);
        sv->out(sink, "CALLS ENGINE CODE: press and release events\n");
        press(g_found, ev);
        unsigned char handled_press = ev[0x10];
        ev[0x10] = 0;
        release(g_found, ev);
        sv->out(sink, "press handled %d, release handled %d\n", handled_press, ev[0x10]);
        return;
    }
    uint32_t modifiers = 0;
    sv->out(sink, "CALLS ENGINE CODE: OnClick\n");
    on_click(g_found, &modifiers);
    sv->out(sink, "OnClick returned\n");
}
