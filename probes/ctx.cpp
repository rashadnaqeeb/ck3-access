// A widget's data contexts, and a .gui expression evaluated in them (research; Mac arm64 only).
// build/research/widget_context_expression.md has the reading this checks.
//   arg = "ANCESTOR#N"          the Nth (from 0) visible button under the visible widget named ANCESTOR: its chain up,
//                               each widget's data properties (+0xe0) and contexts (+0xa8 list, +0xb4 count; 0x30
//                               each: variant index +0x20, type +0x28, enabled +0x2c)
//   arg = "ANCESTOR#N|EXPR"     the same, then EXPR evaluated in that button's contexts: the types gathered up the
//                               chain, FetchWidgetAndParentContexts, SetCurrentContexts, PdxDataParseAndLocalize,
//                               SetCurrentContexts(previous); under the game-state lock. CALLS ENGINE CODE.
#include <string>
#include <vector>

#include "game.h"
using namespace game;

namespace {
const void* g_ti_widget;
const void* g_ti_button;
std::vector<void*> g_buttons;

struct View { const char* data; int32_t size; uint8_t flag; uint8_t pad[3]; };
struct Entry { const void* object; int32_t type; uint8_t is_const; uint8_t pad[3]; };
struct Array { Entry* data; int32_t capacity; int32_t size; void* allocator; };

using Fetch = void (*)(void* widget, Entry* entries, int count);
using SetCurrent = const void* (*)(const void* array);
using GetCurrent = const void* (*)();
using Localize = std::string (*)(const View*, const void* pairs, int count, const void* container, void* callback);
using LockCtor = void (*)(void*, int, const char*);
using LockDtor = void (*)(void*);

bool shown(const Services* sv, void* w) {
    uint16_t flags = 0;
    rd(sv, w, kWidgetFlags, &flags);
    return !(flags & 0x8);
}

void children(const Services* sv, void* w, std::vector<void*>& out) {
    void** kids = nullptr;
    int n = 0;
    rd(sv, w, kWidgetChildren, &kids);
    rd(sv, w, kWidgetChildCount, &n);
    for (int i = 0; i < n && n < 5000; i++) {
        void* k = nullptr;
        if (sv->read(kids + i, &k, sizeof k) && k) out.push_back(k);
    }
}

void* find(const Services* sv, void* w, const std::string& name, int depth) {
    if (!shown(sv, w) || class_of(sv, w) == "?" || depth > 200) return nullptr;
    if (str(sv, (char*)w + kWidgetName) == name) return w;
    std::vector<void*> kids;
    children(sv, w, kids);
    for (void* k : kids)
        if (void* f = find(sv, k, name, depth + 1)) return f;
    return nullptr;
}

// the outermost visible buttons under w, in order
void buttons(const Services* sv, void* w, int depth) {
    std::vector<void*> kids;
    children(sv, w, kids);
    for (void* k : kids) {
        if (!shown(sv, k) || class_of(sv, k) == "?" || depth > 60) continue;
        if (__dynamic_cast(k, g_ti_widget, g_ti_button, 0)) g_buttons.push_back(k);
        else buttons(sv, k, depth + 1);
    }
}

void* up(const Services* sv, void* w) {
    void* props = nullptr;
    rd(sv, w, 0xe0, &props);
    void* next = nullptr;
    if (props) rd(sv, props, 0x100, &next);
    if (!next) rd(sv, w, kWidgetParent, &next);
    return next;
}
}  // namespace

extern "C" void probe_run(const Services* sv, void* sink) {
    std::string arg = sv->arg, expr;
    if (size_t bar = arg.find('|'); bar != std::string::npos) { expr = arg.substr(bar + 1); arg = arg.substr(0, bar); }
    size_t hash = arg.find('#');
    const std::string ancestor = arg.substr(0, hash);
    const int index = hash == std::string::npos ? 0 : atoi(arg.c_str() + hash + 1);
    g_ti_widget = sv->sym("__ZTI13CPdxGuiWidget");
    g_ti_button = sv->sym("__ZTI17CPdxGuiButtonBase");
    void* ctx = gui_context(sv);
    void* root = nullptr;
    if (!ctx || !g_ti_button || !rd(sv, ctx, kContextRoot, &root) || !root) { sv->out(sink, "no context\n"); return; }
    void* top = find(sv, root, ancestor, 0);
    if (!top) { sv->out(sink, "no visible widget named '%s'\n", ancestor.c_str()); return; }
    g_buttons.clear();
    buttons(sv, top, 0);
    if (index < 0 || index >= (int)g_buttons.size()) { sv->out(sink, "%zu buttons under it\n", g_buttons.size()); return; }
    void* target = g_buttons[index];
    sv->out(sink, "button %d of %zu at %p\n", index, g_buttons.size(), target);

    std::vector<int> types;
    int depth = 0;
    for (void* w = target; w && depth < 512; w = up(sv, w), ++depth) {
        void* props = nullptr;
        rd(sv, w, 0xe0, &props);
        if (!props) continue;
        char* list = nullptr;
        int count = 0;
        rd(sv, props, 0xa8, &list);
        rd(sv, props, 0xb4, &count);
        void* over = nullptr;
        rd(sv, props, 0x100, &over);
        sv->out(sink, "%3d %s '%s' props %p contexts %d%s\n", depth, class_of(sv, w).c_str(),
                str(sv, (char*)w + kWidgetName).c_str(), props, count, over ? " (data parent override)" : "");
        for (int i = 0; i < count && count < 64 && list; ++i) {
            int variant = -2, type = -2;
            uint8_t enabled = 0;
            const char* e = list + i * 0x30;
            rd(sv, e, 0x20, &variant);
            rd(sv, e, 0x28, &type);
            rd(sv, e, 0x2c, &enabled);
            sv->out(sink, "      variant %d type %d enabled %d\n", variant, type, enabled);
            if (enabled == 1 && variant >= 0 && variant <= 3) {
                bool have = false;
                for (int t : types) have = have || t == type;
                if (!have && types.size() < 32) types.push_back(type);
            }
        }
    }
    if (expr.empty()) return;

    auto fetch = (Fetch)sv->sym(
        "__ZN18CPdxGuiDataManager28FetchWidgetAndParentContextsEP13CPdxGuiWidget8CPdxSpanI22SPdxDataContextAndTypeLi2147483647EE");
    auto set_current = (SetCurrent)sv->sym("__Z18SetCurrentContextsPK9CPdxArrayI22SPdxDataContextAndTypeiE");
    auto get_current = (GetCurrent)sv->sym("__Z18GetCurrentContextsv");
    auto localize = (Localize)sv->sym(
        "__Z23PdxDataParseAndLocalizeRK14CPdxStringViewPK28CPdxDataLocalizeKeyValuePairiRK20CPdxAnyDataContainerP39CPdxDataFactoryMissingStatementCallback");
    auto lock_ctor = (LockCtor)sv->sym("__ZN20CScopedGameStateLockC1E16EGameStateAccessPKc");
    auto lock_dtor = (LockDtor)sv->sym("__ZN20CScopedGameStateLockD1Ev");
    if (!fetch || !set_current || !localize || !lock_ctor || !lock_dtor) { sv->out(sink, "missing a symbol\n"); return; }
    sv->out(sink, "current contexts before: %p\n", get_current ? get_current() : (const void*)-1);

    // Fetch and localize under a guard of the probe's own: a fault there would otherwise leave the game-state lock
    // held and the thread's current contexts pointing at this probe's dead stack, which the game's next
    // localization reads (a fault here on 2026-12-21 was followed by one in the core's next tick and then the game's
    // own crash in CActivityPlanner::RebuildCosts). Whatever happens the contexts are put back and the lock released.
    if (!sv->guarded || sv->abi < 5) { sv->out(sink, "the loader has no guard for probes: not calling\n"); return; }
    struct Run {
        Fetch fetch; SetCurrent set_current; Localize localize; void* target; const Services* sv; void* sink;
        std::vector<int>* types; const std::string* expr; std::string out; const void* previous = nullptr; bool set = false;
    } run{fetch, set_current, localize, target, sv, sink, &types, &expr, {}};
    alignas(16) unsigned char lock[0x48];
    lock_ctor(lock, 1, "ck3access ctx probe");
    char why[256] = {};
    const bool ok = sv->guarded([](void* p) {
        Run& r = *static_cast<Run*>(p);
        std::vector<Entry> entries;
        for (int t : *r.types) entries.push_back(Entry{nullptr, t, 0, {}});
        if (!entries.empty()) r.fetch(r.target, entries.data(), (int)entries.size());
        std::vector<Entry> kept;
        for (const Entry& e : entries) {
            r.sv->out(r.sink, "  fetched type %d -> %p const %d\n", e.type, e.object, e.is_const);
            if (e.object) kept.push_back(e);
        }
        Array array{kept.data(), (int32_t)kept.size(), (int32_t)kept.size(), nullptr};
        alignas(16) unsigned char container[0x168] = {};
        *(void**)container = container + 0x20;
        *(int32_t*)(container + 8) = 8;
        View view{r.expr->data(), (int32_t)r.expr->size(), 0, {}};
        if (!kept.empty()) { r.previous = r.set_current(&array); r.set = true; }
        std::string said = r.localize(&view, nullptr, 0, container, nullptr);
        if (r.set) { r.set_current(r.previous); r.set = false; }
        r.out = said;
    }, &run, why, sizeof why);
    if (run.set) set_current(run.previous);
    lock_dtor(lock);
    if (!ok) { sv->out(sink, "the evaluation %s; contexts put back and the lock released\n", why); return; }
    const std::string& out = run.out;
    sv->out(sink, "after %p\n", get_current ? get_current() : (const void*)-1);
    sv->out(sink, "result: %s\n", one_line(out).c_str());
}
