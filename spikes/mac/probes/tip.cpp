// Ask widgets for their tooltip the way the engine does when the mouse rests on them, without any mouse: build a
// CPdxGuiTooltipEvent (layout read from CPdxGuiTooltipHandler::GetNextToolTip) and hand it to
// CPdxGuiContext::EventHelper. Prints what comes back for the first 30 visible buttons.
// THIS CALLS ENGINE CODE THAT CAN CREATE WIDGETS (a custom tooltip is built and cached on the widget).
#include "game.h"
using namespace game;

struct TooltipEvent {            // [GetNextToolTip]
    void* vptr;                  // vtable for CPdxGuiTooltipEvent + 16
    uint32_t zero, type;         // type 30
    uint8_t flag, pad[3];        // 1
    float x, y;
    uint32_t pad2;
    void* tooltip;               // CPdxGuiTooltip*, filled in by the widget
};

static const void* g_ti_widget;
static const void* g_ti_text;
static void* g_ctx;
static void* g_event_vptr;
static void* (*g_event_helper)(void* ctx, void* from, void* at, void* event);
static int g_left;

static void texts(const Services* sv, void* sink, void* w, int depth) {
    if (class_of(sv, w) == "?" || depth > 40) return;
    if (__dynamic_cast(w, g_ti_widget, g_ti_text, 0)) {
        auto get_text = (const void* (*)(const void*))vslot(sv, w, kSlotGetText);
        std::string t = get_text ? one_line(str(sv, get_text(w), 300)) : "";
        if (!t.empty()) sv->out(sink, "      tooltip widget text: %s\n", t.c_str());
    }
    void** kids = nullptr;
    int n = 0;
    rd(sv, w, kWidgetChildren, &kids);
    rd(sv, w, kWidgetChildCount, &n);
    for (int i = 0; i < n && n < 2000; i++) {
        void* k = nullptr;
        if (sv->read(kids + i, &k, sizeof k) && k) texts(sv, sink, k, depth + 1);
    }
}

static void walk(const Services* sv, void* sink, void* w, int depth, const std::string& label) {
    uint16_t flags = 0;
    rd(sv, w, kWidgetFlags, &flags);
    std::string cls = class_of(sv, w);
    if ((flags & 0x8) || cls == "?" || depth > 60) return;
    std::string name = str(sv, (char*)w + kWidgetName);
    std::string here = label;
    if (!name.empty()) here = name;
    if (g_left > 0 && cls.find("Button") != std::string::npos && cls != "CPdxGuiButtonGroup") {
        g_left--;
        alignas(16) unsigned char tooltip[0x100] = {};
        TooltipEvent ev{g_event_vptr, 0, 30, 1, {}, 0, 0, 0, tooltip};
        void* handled = g_event_helper(g_ctx, w, w, &ev);
        void* text_obj = nullptr;
        void* tip_widget = nullptr;
        memcpy(&text_obj, tooltip, 8);
        memcpy(&tip_widget, tooltip + 0x18, 8);
        sv->out(sink, "%s '%s' (near '%s'): handled by %p, text object %p, tooltip widget %p\n", cls.c_str(), name.c_str(),
                label.c_str(), handled, text_obj, tip_widget);
        if (text_obj)
            for (size_t off : {0x10, 0x28, 0x40}) {
                std::string s = one_line(str(sv, (char*)text_obj + off, 300));
                if (!s.empty()) sv->out(sink, "      text +%#zx: %s\n", off, s.c_str());
            }
        if (tip_widget) texts(sv, sink, tip_widget, 0);
    }
    void** kids = nullptr;
    int n = 0;
    rd(sv, w, kWidgetChildren, &kids);
    rd(sv, w, kWidgetChildCount, &n);
    for (int i = 0; i < n && n < 5000; i++) {
        void* k = nullptr;
        if (sv->read(kids + i, &k, sizeof k) && k) walk(sv, sink, k, depth + 1, here);
    }
}

extern "C" void probe_run(const Services* sv, void* sink) {
    g_left = 30;
    g_ti_widget = sv->sym("__ZTI13CPdxGuiWidget");
    g_ti_text = sv->sym("__ZTI17CPdxGuiTextWidget");
    void* vt = sv->sym("__ZTV19CPdxGuiTooltipEvent");
    g_event_vptr = vt ? (char*)vt + 16 : nullptr;
    g_event_helper = (void* (*)(void*, void*, void*, void*))sv->sym("__ZN14CPdxGuiContext11EventHelperEP13CPdxGuiWidgetS1_P12CPdxGuiEvent");
    g_ctx = gui_context(sv);
    void* root = nullptr;
    if (!g_ctx || !g_event_vptr || !g_event_helper || !rd(sv, g_ctx, kContextRoot, &root) || !root) {
        sv->out(sink, "missing: ctx %p event vtable %p EventHelper %p\n", g_ctx, g_event_vptr, (void*)g_event_helper);
        return;
    }
    sv->out(sink, "CALLS ENGINE CODE (tooltip events)\n");
    walk(sv, sink, root, 0, "");
}
