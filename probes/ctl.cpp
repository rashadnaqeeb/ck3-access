// The state of controls: check buttons, scroll bars (sliders), dropdowns, and what differs between sibling buttons.
// Research for the control members src/game/gui.cpp reads. Works on every VISIBLE control under the root.
//   /probe?name=ctl                 list every check button, scroll bar and dropdown with the members read
//   /probe?name=ctl&arg=diff:NAME   the bytes that differ between the button children of the widget whose FIRST
//                                   button child has a text child reading NAME (a tab row: which one is down?)
//   /probe?name=ctl&arg=expand:N    CALLS CPdxGuiDropdown::ToggleExpand() on the Nth dropdown listed
//   /probe?name=ctl&arg=inc:N       CALLS OnIncreasedPressed() then OnReleased() on the Nth scroll bar listed
//   /probe?name=ctl&arg=dec:N       the same with OnDecreasePressed()
//   /probe?name=ctl&arg=check:N     CALLS OnClick on the Nth check button and reads its flag straight after
//   /probe?name=ctl&arg=scroll:N    CALLS ScrollToWidget on the scroll area above the Nth check button
#include "game.h"
#include <vector>

using namespace game;

static const void *g_ti_widget, *g_ti_text, *g_ti_check, *g_ti_scroll, *g_ti_drop, *g_ti_button, *g_ti_area;
static std::vector<void*> g_checks, g_scrolls, g_drops;

static bool is(const void* w, const void* ti) { return ti && __dynamic_cast(w, g_ti_widget, ti, 0); }

static std::vector<void*> kids(const Services* sv, void* w) {
    void** p = nullptr;
    int n = 0;
    std::vector<void*> out;
    rd(sv, w, kWidgetChildren, &p);
    rd(sv, w, kWidgetChildCount, &n);
    if (n < 0 || n > 5000) return out;
    for (int i = 0; i < n; i++) {
        void* k = nullptr;
        if (sv->read(p + i, &k, sizeof k) && k && sv->vtable_name(k)) out.push_back(k);
    }
    return out;
}

static std::string text_of(const Services* sv, void* w) {
    if (!is(w, g_ti_text)) return "";
    auto get_text = (const void* (*)(const void*))vslot(sv, w, kSlotGetText);
    return get_text ? one_line(str(sv, get_text(w), 80)) : "";
}

static void collect(const Services* sv, void* w, int depth) {
    uint16_t flags = 0;
    rd(sv, w, kWidgetFlags, &flags);
    if ((flags & 0x8) || depth > 60) return;
    if (is(w, g_ti_check)) g_checks.push_back(w);
    if (is(w, g_ti_scroll)) g_scrolls.push_back(w);
    if (is(w, g_ti_drop)) g_drops.push_back(w);
    for (void* k : kids(sv, w)) collect(sv, k, depth + 1);
}

static void* find_row(const Services* sv, void* w, const char* label, int depth) {
    uint16_t flags = 0;
    rd(sv, w, kWidgetFlags, &flags);
    if ((flags & 0x8) || depth > 60) return nullptr;
    for (void* k : kids(sv, w)) {
        if (is(k, g_ti_button))
            for (void* t : kids(sv, k))
                if (text_of(sv, t) == label) return w;
        break;   // only the FIRST child decides
    }
    for (void* k : kids(sv, w))
        if (void* r = find_row(sv, k, label, depth + 1)) return r;
    return nullptr;
}

extern "C" void probe_run(const Services* sv, void* sink) {
    g_ti_widget = sv->sym("__ZTI13CPdxGuiWidget");
    g_ti_text = sv->sym("__ZTI17CPdxGuiTextWidget");
    g_ti_check = sv->sym("__ZTI18CPdxGuiCheckButton");
    g_ti_scroll = sv->sym("__ZTI16CPdxGuiScrollBar");
    g_ti_drop = sv->sym("__ZTI15CPdxGuiDropdown");
    g_ti_button = sv->sym("__ZTI17CPdxGuiButtonBase");
    g_ti_area = sv->sym("__ZTI17CPdxGuiScrollArea");
    g_checks.clear(); g_scrolls.clear(); g_drops.clear();
    void* ctx = gui_context(sv);
    void* root = nullptr;
    if (!ctx || !rd(sv, ctx, kContextRoot, &root) || !root) { sv->out(sink, "no GUI\n"); return; }
    sv->out(sink, "typeinfo check %p scroll %p drop %p area %p\n", g_ti_check, g_ti_scroll, g_ti_drop, g_ti_area);
    collect(sv, root, 0);
    const std::string arg = sv->arg;
    const size_t colon = arg.find(':');
    const std::string cmd = arg.substr(0, colon), val = colon == std::string::npos ? "" : arg.substr(colon + 1);
    const size_t n = (size_t)atoi(val.c_str());

    if (cmd == "diff") {
        void* row = find_row(sv, root, val.c_str(), 0);
        if (!row) { sv->out(sink, "no row whose first button reads '%s'\n", val.c_str()); return; }
        std::vector<void*> buttons;
        for (void* k : kids(sv, row)) if (is(k, g_ti_button)) buttons.push_back(k);
        std::vector<std::vector<unsigned char>> mem(buttons.size(), std::vector<unsigned char>(0x8c0));
        for (size_t i = 0; i < buttons.size(); i++) sv->read(buttons[i], mem[i].data(), 0x8c0);
        for (size_t i = 0; i < buttons.size(); i++) {
            void* gfx = nullptr;
            unsigned char down = 9;
            rd(sv, buttons[i], 0xc8, &gfx);
            if (gfx) rd(sv, gfx, 0x254, &down);
            sv->out(sink, "button %zu gfx %s down %d\n", i, gfx ? class_of(sv, gfx).c_str() : "none", down);
            sv->out(sink, "button %zu +0x8a8:", i);
            for (size_t off = 0x8a8; off < 0x8c0; off++) sv->out(sink, " %02x", mem[i][off]);
            sv->out(sink, "\n");
        }
        for (size_t off = 0; off < 0x8c0; off++) {
            // the odd one out: one button differs here and all the others agree with each other
            if (buttons.size() < 3) break;
            int odd = 0;
            for (size_t i = 0; i < buttons.size(); i++) {
                bool alone = true, rest_same = true;
                const size_t ref = i == 0 ? 1 : 0;
                for (size_t j = 0; j < buttons.size(); j++) {
                    if (j == i) continue;
                    if (mem[j][off] == mem[i][off]) alone = false;
                    if (mem[j][off] != mem[ref][off]) rest_same = false;
                }
                if (alone && rest_same) odd++;
            }
            if (!odd) continue;
            sv->out(sink, "+0x%zx:", off);
            for (size_t i = 0; i < buttons.size(); i++) sv->out(sink, " %d", mem[i][off]);
            sv->out(sink, "\n");
        }
        return;
    }
    if (cmd == "expand" && n < g_drops.size()) {
        auto toggle = (void (*)(void*))sv->sym("__ZN15CPdxGuiDropdown12ToggleExpandEv");
        if (toggle) toggle(g_drops[n]);
        sv->out(sink, "ToggleExpand %p on dropdown %zu\n", (void*)toggle, n);
        return;
    }
    if ((cmd == "inc" || cmd == "dec") && n < g_scrolls.size()) {
        auto press = (void (*)(void*))sv->sym(cmd == "inc" ? "__ZN16CPdxGuiScrollBar18OnIncreasedPressedEv"
                                                           : "__ZN16CPdxGuiScrollBar17OnDecreasePressedEv");
        auto release = (void (*)(void*))sv->sym("__ZN16CPdxGuiScrollBar10OnReleasedEv");
        float before = 0, after = 0;
        rd(sv, g_scrolls[n], 0x3f0, &before);
        if (press && release) { press(g_scrolls[n]); release(g_scrolls[n]); }
        rd(sv, g_scrolls[n], 0x3f0, &after);
        void* box = nullptr;
        rd(sv, g_scrolls[n], kWidgetParent, &box);
        if (box) for (void* k : kids(sv, box)) if (is(k, g_ti_text)) sv->out(sink, "sibling text right after: '%s'\n", text_of(sv, k).c_str());
        sv->out(sink, "%s scroll bar %zu: %g -> %g (press %p release %p)\n", cmd.c_str(), n, before, after,
                (void*)press, (void*)release);
        return;
    }
    if (cmd == "check" && n < g_checks.size()) {
        auto click = (void (*)(void*, const uint32_t*))sv->sym("__ZN17CPdxGuiButtonBase7OnClickERK13SKeyModifiers");
        unsigned char before = 9, after = 9;
        rd(sv, g_checks[n], 0x8e8, &before);
        const uint32_t none = 0;
        if (click) click(g_checks[n], &none);
        rd(sv, g_checks[n], 0x8e8, &after);
        sv->out(sink, "check %zu clicked: %d -> %d right after\n", n, before, after);
        return;
    }
    if (cmd == "scroll" && n < g_checks.size()) {
        void* area = nullptr;
        void* w = g_checks[n];
        for (int i = 0; i < 40 && w; i++) {
            void* p = nullptr;
            rd(sv, w, kWidgetParent, &p);
            if (p && is(p, g_ti_area)) { area = p; break; }
            w = p;
        }
        auto scroll = (void (*)(void*, const void*, const void*))sv->sym(
            "__ZN17CPdxGuiScrollArea14ScrollToWidgetEPK13CPdxGuiWidgetRK13SPdxGuiMargin");
        float margin[4] = {0, 0, 0, 0};
        if (area && scroll) scroll(area, g_checks[n], margin);
        sv->out(sink, "ScrollToWidget %p area %p check %zu\n", (void*)scroll, area, n);
        return;
    }

    for (size_t i = 0; i < g_checks.size(); i++) {
        unsigned char checked = 9, self = 9;
        rd(sv, g_checks[i], 0x8e8, &checked);
        rd(sv, g_checks[i], 0x8e9, &self);
        sv->out(sink, "check %zu '%s' checked %d self-toggling %d\n", i, str(sv, (char*)g_checks[i] + kWidgetName).c_str(),
                checked, self);
    }
    for (size_t i = 0; i < g_scrolls.size(); i++) {
        float f[6] = {};
        sv->read((char*)g_scrolls[i] + 0x3f0, f, sizeof f);
        int direction = -1;
        rd(sv, g_scrolls[i], 0x408, &direction);
        void* parent = nullptr;
        rd(sv, g_scrolls[i], kWidgetParent, &parent);
        sv->out(sink, "scroll %zu '%s' value %g min %g max %g step %g page %g wheel %g direction %d in-area %d\n", i,
                str(sv, (char*)g_scrolls[i] + kWidgetName).c_str(), f[0], f[1], f[2], f[3], f[4], f[5], direction,
                parent && is(parent, g_ti_area));
    }
    for (size_t i = 0; i < g_drops.size(); i++) {
        int index = -9;
        rd(sv, g_drops[i], 0x404, &index);
        sv->out(sink, "drop %zu '%s' selected index %d\n", i, str(sv, (char*)g_drops[i] + kWidgetName).c_str(), index);
    }
}
