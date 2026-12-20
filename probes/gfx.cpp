// What draws a widget: for the text widget reading ARG, every widget from it up to the surface, with its class, the
// class of its drawing object (the widget's "gfx type"), and that object's bytes from +0x238 to +0x258, where the
// button drawing classes keep their frames and their `down` flag. Research for game::pressed_in.
//   /probe?name=gfx&arg=TEXT
#include "game.h"
#include <vector>

using namespace game;

static const void *g_ti_widget, *g_ti_text;

static void* find_text(const Services* sv, void* w, const std::string& want, int depth) {
    uint16_t flags = 0;
    rd(sv, w, kWidgetFlags, &flags);
    if ((flags & 0x8) || depth > 60) return nullptr;
    if (__dynamic_cast(w, g_ti_widget, g_ti_text, 0)) {
        auto get_text = (const void* (*)(const void*))vslot(sv, w, kSlotGetText);
        if (get_text && str(sv, get_text(w), 200).find(want) != std::string::npos) return w;
    }
    void** p = nullptr;
    int n = 0;
    rd(sv, w, kWidgetChildren, &p);
    rd(sv, w, kWidgetChildCount, &n);
    for (int i = 0; i < n && i < 5000; i++) {
        void* k = nullptr;
        if (sv->read(p + i, &k, sizeof k) && k && sv->vtable_name(k))
            if (void* r = find_text(sv, k, want, depth + 1)) return r;
    }
    return nullptr;
}

extern "C" void probe_run(const Services* sv, void* sink) {
    g_ti_widget = sv->sym("__ZTI13CPdxGuiWidget");
    g_ti_text = sv->sym("__ZTI17CPdxGuiTextWidget");
    void* ctx = gui_context(sv);
    void* root = nullptr;
    if (!ctx || !rd(sv, ctx, kContextRoot, &root) || !root) { sv->out(sink, "no GUI\n"); return; }
    void* w = find_text(sv, root, sv->arg, 0);
    if (!w) { sv->out(sink, "no visible text contains '%s'\n", sv->arg); return; }
    // The text's siblings too (a radio button beside its caption), with 0x60 bytes from +0x220.
    void* parent0 = nullptr;
    rd(sv, w, kWidgetParent, &parent0);
    if (parent0) {
        void** p = nullptr;
        int n = 0;
        rd(sv, parent0, kWidgetChildren, &p);
        rd(sv, parent0, kWidgetChildCount, &n);
        for (int i = 0; i < n && i < 50; i++) {
            void* k = nullptr;
            if (!sv->read(p + i, &k, sizeof k) || !k) continue;
            void* gfx = nullptr;
            rd(sv, k, 0xc8, &gfx);
            unsigned char bytes[0x60] = {};
            if (gfx) sv->read((char*)gfx + 0x100, bytes, sizeof bytes);
            std::string hex;
            char b[8];
            for (int j = 0; j < 0x60; j++) { snprintf(b, sizeof b, "%02x%s", bytes[j], j % 16 == 15 ? " | " : " "); hex += b; }
            sv->out(sink, "sibling %s '%s' drawn by %s; +0x100: %s\n", class_of(sv, k).c_str(), str(sv, (char*)k + kWidgetName).c_str(),
                    gfx ? class_of(sv, gfx).c_str() : "nothing", hex.c_str());
        }
    }
    for (int up = 0; up < 8 && w; up++) {
        void* gfx = nullptr;
        rd(sv, w, 0xc8, &gfx);
        unsigned char bytes[0x20] = {};
        if (gfx) sv->read((char*)gfx + 0x238, bytes, sizeof bytes);
        std::string hex;
        char b[8];
        for (unsigned char c : bytes) { snprintf(b, sizeof b, "%02x ", c); hex += b; }
        sv->out(sink, "%s '%s'\n    drawn by %s; +0x238: %s\n", class_of(sv, w).c_str(), str(sv, (char*)w + kWidgetName).c_str(),
                gfx ? class_of(sv, gfx).c_str() : "nothing", gfx ? hex.c_str() : "");
        void* parent = nullptr;
        rd(sv, w, kWidgetParent, &parent);
        w = parent;
    }
}
