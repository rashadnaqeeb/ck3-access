// The game's tag-tooltip helper: a global that keeps every tooltip widget made for a linked word, until the
// process exits. `(anonymous namespace)::TooltipHelper` in source/interface/tag_tooltip_callbacks.cpp: an array of
// 16-byte entries { the widget that asked, a counted holder (CPdxGuiReloadableWidget, the tooltip widget at +0x60) },
// data pointer at +0, count at +0xc [STooltipHelper::GetTooltipWidget, ~STooltipHelper, both read whole 2026-11-18].
// Reads only; safe on the server thread (&thread=here), also in a process that is hung on its way out.
#include "game.h"

using namespace game;

extern "C" void probe_run(const Services* sv, void* sink) {
    void* helper = sv->sym("__ZN12_GLOBAL__N_113TooltipHelperE");
    if (!helper) { sv->out(sink, "no such symbol\n"); return; }
    void* data = nullptr;
    int count = 0;
    if (!rd(sv, helper, 0, &data) || !rd(sv, helper, 0xc, &count)) { sv->out(sink, "the helper cannot be read\n"); return; }
    sv->out(sink, "helper %p: data %p, %d entries\n", helper, data, count);
    for (int i = 0; data && i < count && i < 64; i++) {
        void* owner = nullptr;
        void* holder = nullptr;
        if (!sv->read((char*)data + i * 16, &owner, 8) || !sv->read((char*)data + i * 16 + 8, &holder, 8)) {
            sv->out(sink, "%d: entry unreadable\n", i);
            continue;
        }
        int refs = -1;
        void* widget = nullptr;
        const bool holder_ok = holder && rd(sv, holder, 8, &refs) && rd(sv, holder, 0x60, &widget);
        const char* holder_class = holder_ok ? sv->vtable_name(holder) : nullptr;
        const char* widget_class = widget ? sv->vtable_name(widget) : nullptr;
        uintptr_t vptr = 0;
        const bool widget_readable = widget && sv->read(widget, &vptr, sizeof vptr);
        sv->out(sink, "%d: owner %p (%s), holder %p (%s, %d refs), widget %p: %s", i, owner,
                owner && sv->vtable_name(owner) ? sv->vtable_name(owner) : "not a live object", holder,
                holder_class ? holder_class : holder_ok ? "unknown class" : "unreadable", refs, widget,
                !widget ? "null" : !widget_readable ? "MEMORY GONE" : widget_class ? widget_class : "readable, but not an object the game knows");
        if (widget_class) sv->out(sink, " name '%s'", str(sv, (char*)widget + kWidgetName).c_str());
        sv->out(sink, "\n");
    }
}
