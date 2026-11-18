// Dump the live widget tree as indented text: class, name, state, text, tooltip.
//   /probe?name=tree                visible widgets only (a hidden widget hides its whole subtree)
//   /probe?name=tree&arg=all        hidden ones too
//   /probe?name=tree&arg=info       also the game's own GetWidgetInfo() for the first 15 named widgets, to compare
// Reads memory, and calls two engine functions per widget: virtual GetText() on text widgets and GetTooltip().
#include "game.h"

using namespace game;

static const void* g_ti_widget;
static const void* g_ti_text;
static const void* (*g_get_tooltip)(const void*);
static int g_count, g_hidden, g_info_left;
static bool g_all;

static void walk(const Services* sv, void* sink, void* w, int depth) {
    uint16_t flags = 0;
    rd(sv, w, kWidgetFlags, &flags);
    bool hidden = flags & 0x8;
    if (hidden) g_hidden++;
    if (hidden && !g_all) return;
    g_count++;
    std::string cls = class_of(sv, w), name = str(sv, (char*)w + kWidgetName);
    std::string text, tip;
    if (cls != "?") {
        if (__dynamic_cast(w, g_ti_widget, g_ti_text, 0)) {
            auto get_text = (const void* (*)(const void*))vslot(sv, w, kSlotGetText);
            if (get_text) text = one_line(str(sv, get_text(w), 160));
        }
        if (g_get_tooltip) tip = one_line(str(sv, g_get_tooltip(w), 100));
    }
    void** kids = nullptr;
    int n = 0;
    rd(sv, w, kWidgetChildren, &kids);
    rd(sv, w, kWidgetChildCount, &n);
    sv->out(sink, "%*s%s", depth * 2, "", cls.c_str());
    if (!name.empty()) sv->out(sink, " '%s'", name.c_str());
    if (hidden) sv->out(sink, " [hidden]");
    if (flags & 0x2) sv->out(sink, " [disabled]");
    if (!text.empty()) sv->out(sink, " text=\"%s\"", text.c_str());
    if (!tip.empty()) sv->out(sink, " tooltip=\"%s\"", tip.c_str());
    sv->out(sink, "\n");
    if (g_info_left > 0 && !name.empty() && cls != "?") {
        auto info = (void (*)(const void*, std::string*))vslot(sv, w, kSlotGetWidgetInfo);
        std::string s;                      // CUTF8String& is a libc++ std::string& (same library as the game's)
        if (info) info(w, &s);
        sv->out(sink, "%*s  GetWidgetInfo: %s\n", depth * 2, "", one_line(s).c_str());
        g_info_left--;
    }
    if (cls == "?" || n < 0 || n > 5000 || depth > 60) return;
    for (int i = 0; i < n; i++) {
        void* k = nullptr;
        if (sv->read(kids + i, &k, sizeof k) && k) walk(sv, sink, k, depth + 1);
    }
}

extern "C" void probe_run(const Services* sv, void* sink) {
    g_count = g_hidden = 0;
    g_all = !strcmp(sv->arg, "all");
    g_info_left = !strcmp(sv->arg, "info") ? 15 : 0;
    g_ti_widget = sv->sym("__ZTI13CPdxGuiWidget");
    g_ti_text = sv->sym("__ZTI17CPdxGuiTextWidget");
    g_get_tooltip = (const void* (*)(const void*))sv->sym("__ZNK13CPdxGuiWidget10GetTooltipEv");
    void* ctx = gui_context(sv);
    void* root = nullptr;
    if (!ctx || !rd(sv, ctx, kContextRoot, &root) || !root) { sv->out(sink, "no GUI context (%p) or root\n", ctx); return; }
    sv->out(sink, "context %p root %p typeinfo %p %p\n", ctx, root, g_ti_widget, g_ti_text);
    walk(sv, sink, root, 0);
    sv->out(sink, "-- %d widgets printed, %d hidden met\n", g_count, g_hidden);
}
