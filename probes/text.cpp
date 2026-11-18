// Show the exact bytes of widget text, to learn the game's formatting markup. arg = a substring of the widget's text.
#include "game.h"
using namespace game;

static const void* g_ti_widget;
static const void* g_ti_text;
static int g_left;

static void walk(const Services* sv, void* sink, void* w, int depth) {
    uint16_t flags = 0;
    rd(sv, w, kWidgetFlags, &flags);
    if ((flags & 0x8) || class_of(sv, w) == "?" || depth > 60) return;
    if (g_left > 0 && __dynamic_cast(w, g_ti_widget, g_ti_text, 0)) {
        auto get_text = (const void* (*)(const void*))vslot(sv, w, kSlotGetText);
        std::string t = get_text ? str(sv, get_text(w), 400) : "";
        if (!t.empty() && t.find(sv->arg) != std::string::npos) {
            g_left--;
            for (unsigned char c : t) {
                if (c >= 0x20 && c < 0x7f) sv->out(sink, "%c", c);
                else sv->out(sink, "<%02x>", c);
            }
            sv->out(sink, "\n");
        }
    }
    void** kids = nullptr;
    int n = 0;
    rd(sv, w, kWidgetChildren, &kids);
    rd(sv, w, kWidgetChildCount, &n);
    for (int i = 0; i < n && n < 5000; i++) {
        void* k = nullptr;
        if (sv->read(kids + i, &k, sizeof k) && k) walk(sv, sink, k, depth + 1);
    }
}

extern "C" void probe_run(const Services* sv, void* sink) {
    g_left = 12;
    g_ti_widget = sv->sym("__ZTI13CPdxGuiWidget");
    g_ti_text = sv->sym("__ZTI17CPdxGuiTextWidget");
    void* ctx = gui_context(sv);
    void* root = nullptr;
    if (ctx && rd(sv, ctx, kContextRoot, &root) && root) walk(sv, sink, root, 0);
}
