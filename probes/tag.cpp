// Resolve a text link the way the engine does when the mouse rests on a linked word, without a mouse: the tag a
// formatted text carries after `TOOLTIP:` (for example GAME_CONCEPT,culture) is handed to
// CPdxGuiContext::CallTagTooltipCallbacks with a tooltip event, as CPdxGuiTextWidget::TooltipEvent does once it has
// found the tag under the mouse. Prints the tooltip that comes back.
//   /probe?name=tag                       list the visible text widgets whose text carries a TOOLTIP: tag
//   /probe?name=tag&arg=GAME_CONCEPT,culture         resolve it, with the first such text widget as the source
//   /probe?name=tag&arg=GAME_CONCEPT,culture@null    resolve it with no source widget
// THIS CALLS ENGINE CODE THAT CAN CREATE WIDGETS.
#include "game.h"
#include <vector>
using namespace game;

struct TooltipEvent {            // [CPdxGuiTooltipHandler::GetNextToolTip; position at +0x14, tooltip at +0x20]
    void* vptr;
    uint32_t zero, type;
    uint8_t flag, pad[3];
    float x, y;
    uint32_t pad2;
    void* tooltip;
};

static const void* g_ti_widget;
static const void* g_ti_text;
static std::vector<void*> g_sources;

static std::string text_of(const Services* sv, void* w, size_t cap) {
    if (!__dynamic_cast(w, g_ti_widget, g_ti_text, 0)) return "";
    auto get_text = (const void* (*)(const void*))vslot(sv, w, kSlotGetText);
    return get_text ? str(sv, get_text(w), cap) : "";
}

static void collect(const Services* sv, void* w, int depth) {
    uint16_t flags = 0;
    rd(sv, w, kWidgetFlags, &flags);
    if ((flags & 0x8) || class_of(sv, w) == "?" || depth > 60) return;
    if (text_of(sv, w, 2000).find("TOOLTIP:") != std::string::npos) g_sources.push_back(w);
    void** kids = nullptr;
    int n = 0;
    rd(sv, w, kWidgetChildren, &kids);
    rd(sv, w, kWidgetChildCount, &n);
    for (int i = 0; i < n && n < 5000; i++) {
        void* k = nullptr;
        if (sv->read(kids + i, &k, sizeof k) && k) collect(sv, k, depth + 1);
    }
}

static std::string visible_bytes(std::string s) {
    std::string o;
    for (unsigned char c : s) {
        if (c == 0x15) o += "<15>"; else if (c == 0x16) o += "<16>"; else if (c == '\n') o += "<nl>"; else o += (char)c;
    }
    return o;
}

static void dump(const Services* sv, void* sink, void* w, int depth) {
    if (class_of(sv, w) == "?" || depth > 40) return;
    uint16_t flags = 0;
    rd(sv, w, kWidgetFlags, &flags);
    std::string t = visible_bytes(text_of(sv, w, 1500));
    sv->out(sink, "%*s%s '%s'%s%s%s\n", depth * 2 + 4, "", class_of(sv, w).c_str(), str(sv, (char*)w + kWidgetName).c_str(),
            (flags & 0x8) ? " [hidden]" : "", t.empty() ? "" : " text=", t.c_str());
    void** kids = nullptr;
    int n = 0;
    rd(sv, w, kWidgetChildren, &kids);
    rd(sv, w, kWidgetChildCount, &n);
    for (int i = 0; i < n && n < 2000; i++) {
        void* k = nullptr;
        if (sv->read(kids + i, &k, sizeof k) && k) dump(sv, sink, k, depth + 1);
    }
}

extern "C" void probe_run(const Services* sv, void* sink) {
    g_ti_widget = sv->sym("__ZTI13CPdxGuiWidget");
    g_ti_text = sv->sym("__ZTI17CPdxGuiTextWidget");
    g_sources.clear();
    void* ctx = gui_context(sv);
    void* root = nullptr;
    if (!ctx || !rd(sv, ctx, kContextRoot, &root) || !root) { sv->out(sink, "no GUI\n"); return; }
    collect(sv, root, 0);
    std::string arg = sv->arg;
    if (arg.empty()) {
        for (void* w : g_sources)
            sv->out(sink, "%s '%s': %s\n", class_of(sv, w).c_str(), str(sv, (char*)w + kWidgetName).c_str(),
                    visible_bytes(text_of(sv, w, 600)).c_str());
        sv->out(sink, "-- %zu text widgets with a link\n", g_sources.size());
        return;
    }
    bool no_source = false;
    if (arg.size() > 5 && arg.compare(arg.size() - 5, 5, "@null") == 0) { no_source = true; arg.resize(arg.size() - 5); }
    void* source = no_source || g_sources.empty() ? nullptr : g_sources[0];
    void* vt = sv->sym("__ZTV19CPdxGuiTooltipEvent");
    auto call = (bool (*)(void*, void*, void*, const std::string*))sv->sym(
        "__ZNK14CPdxGuiContext23CallTagTooltipCallbacksEP17CPdxGuiTextWidgetP19CPdxGuiTooltipEventRK7CString");
    if (!vt || !call) { sv->out(sink, "missing: event vtable %p CallTagTooltipCallbacks %p\n", vt, (void*)call); return; }
    alignas(16) unsigned char tooltip[0x100] = {};
    TooltipEvent ev{(char*)vt + 16, 0, 30, 1, {}, 0, 0, 0, tooltip};
    const std::string tag = arg;   // CString is a libc++ std::string, the same library the game uses
    sv->out(sink, "CALLS ENGINE CODE: CallTagTooltipCallbacks('%s') with source %p (%s)\n", tag.c_str(), source,
            source ? class_of(sv, source).c_str() : "none");
    const bool handled = call(ctx, source, &ev, &tag);
    void* text_obj = nullptr;
    void* tip_widget = nullptr;
    memcpy(&text_obj, tooltip, 8);
    memcpy(&tip_widget, tooltip + 0x18, 8);
    sv->out(sink, "handled %d, text object %p, tooltip widget %p\n", handled, text_obj, tip_widget);
    sv->out(sink, "tooltip bytes:");
    for (int i = 0; i < 0x60; i++) sv->out(sink, "%s%02x", i % 8 ? " " : "\n  ", tooltip[i]);
    sv->out(sink, "\n");
    if (text_obj)
        for (size_t off : {0x10, 0x28, 0x40}) {
            std::string s = visible_bytes(str(sv, (char*)text_obj + off, 1500));
            if (!s.empty()) sv->out(sink, "  text +%#zx: %s\n", off, s.c_str());
        }
    if (tip_widget) {
        // What CPdxGuiContext::UpdateActiveTooltip does when it activates a tooltip widget: make it visible, then
        // have the data manager (context +0x3a0) fill in its bound properties for the context's tick (+0x434).
        auto set_visible = (void (*)(void*, bool, bool))sv->sym("__ZN13CPdxGuiWidget10SetVisibleEbb");
        auto update = (void (*)(void*, void*, unsigned short))sv->sym("__ZN18CPdxGuiDataManager20UpdateDataPropertiesEP13CPdxGuiWidgett");
        void* manager = nullptr;
        unsigned short tick = 0;
        rd(sv, ctx, 0x3a0, &manager);
        rd(sv, ctx, 0x434, &tick);
        sv->out(sink, "SetVisible %p UpdateDataProperties %p manager %p tick %u\n", (void*)set_visible, (void*)update, manager, tick);
        if (set_visible && update && manager) {
            set_visible(tip_widget, true, false);
            update(manager, tip_widget, tick);
            dump(sv, sink, tip_widget, 0);
            set_visible(tip_widget, false, false);
        } else dump(sv, sink, tip_widget, 0);
    }
}
