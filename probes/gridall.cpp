// Whether a grid builds only the entries in view: CPdxGuiGridBox+0x3f2, set by the constructor's bool (a
// fixedgridbox: 1) and read by GetVisibleSlots and SGridBoxDataHandler::Update (all slots when 0). For every shown
// widget named ARG: the flag and how many children it has; with `clear:NAME`, the flag cleared first.
// Research for reading a long list whole.
//   /probe?name=gridall&arg=decisions_in_group
#include "game.h"
#include <vector>

using namespace game;

static void find_all(const Services* sv, void* w, const std::string& want, int depth, std::vector<void*>& out) {
    uint16_t flags = 0;
    rd(sv, w, kWidgetFlags, &flags);
    if ((flags & 0x8) || depth > 60) return;
    if (str(sv, (char*)w + kWidgetName, 100) == want) out.push_back(w);
    void** p = nullptr;
    int n = 0;
    rd(sv, w, kWidgetChildren, &p);
    rd(sv, w, kWidgetChildCount, &n);
    for (int i = 0; i < n && i < 5000; i++) {
        void* k = nullptr;
        if (sv->read(p + i, &k, sizeof k) && k && sv->vtable_name(k)) find_all(sv, k, want, depth + 1, out);
    }
}

extern "C" void probe_run(const Services* sv, void* sink) {
    void* ctx = gui_context(sv);
    void* root = nullptr;
    if (!ctx || !rd(sv, ctx, kContextRoot, &root) || !root) { sv->out(sink, "no GUI\n"); return; }
    std::string want = sv->arg;
    const bool clear = want.rfind("clear:", 0) == 0;
    if (clear) want = want.substr(6);
    std::vector<void*> grids;
    find_all(sv, root, want, 0, grids);
    for (void* g : grids) {
        if (class_of(sv, g) != "CPdxGuiFixedGridBox" && class_of(sv, g) != "CPdxGuiGridBox" && class_of(sv, g) != "CPdxGuiDynamicGridBox") {
            sv->out(sink, "%p %s: not a grid\n", g, class_of(sv, g).c_str());
            continue;
        }
        uint8_t fixed = 0;
        rd(sv, g, 0x3f2, &fixed);
        int n = 0, built = 0;
        rd(sv, g, kWidgetChildCount, &n);
        rd(sv, g, 0x3dc, &built);
        sv->out(sink, "%p %s: in-view-only %d, children %d, built entries %d\n", g, class_of(sv, g).c_str(), fixed, n, built);
        if (clear && fixed) *((uint8_t*)g + 0x3f2) = 0;
    }
}
