// The map for the two navigation designs, checked live (research; Mac arm64, game 1.21.0 only). Game PAUSED.
//   /probe?name=geo&arg=tree:45     county neighbours; the de jure chain up with centres; a duchy's de jure children;
//                                   the de facto chain up; the holder's held titles and vassal count; titles per tier
//   /probe?name=geo&arg=regions:45,710   the geographical regions a province lists
//   /probe?name=geo&arg=fog         the fog-of-war levels, and every army split into visible and hidden
//   /probe?name=geo&arg=river:X,Y   the river image at column X, memory row Y and at the flipped row
//   /probe?name=geo&arg=modes       the map-mode database and the current mode
// Offsets: the research agents' static readings of 2026-11-19 (docs/game-facts.md, "The map for the two navigation
// designs"); the calls were read whole here: PdxDataLocalizeEx<.., CLandedTitle const*&> (scope TITLE, as the
// province one), CLandedTitle::GetDejureCenter (member, a CPixel through x8), CApplication::AccessInstancePtr
// (static, the application), CFogOfWarGraphics::IsCountyVisible ([this+0x98][index] & mask). Every read goes
// through sv->read; simulation data is read under CScopedGameStateLock(1).
#include "game.h"
#include <cstdio>
#include <map>
#include <vector>

namespace {
struct RetStr { unsigned char b[24]; };
struct Pixel24 { int x, y; unsigned char pad[16]; };   // returned through x8 (the callee writes 8 bytes)
struct View { const char* p; int n; uint8_t flag; };
using LockCtor = void (*)(void*, int, const char*);
using LockDtor = void (*)(void*);
using Localize = RetStr (*)(const View*, void*, const char*, const void**);
using Center = Pixel24 (*)(const void*);

const Services* S;
template <class T> T at(const void* base, size_t off) {
    T v{};
    if (base) game::rd(S, base, off, &v);
    return v;
}
std::string take(RetStr r) {
    std::string s = game::str(S, r.b, 2000);
    if (r.b[23] & 0x80) { void* p; memcpy(&p, r.b, 8); ::operator delete(p); }
    return game::one_line(s);
}
const void* by_ref(const char* db_sym, uint32_t ref, size_t id_off) {
    if (ref == 0xffffffffu) return nullptr;
    auto dbp = (void**)S->sym(db_sym);
    void* db = dbp ? at<void*>(dbp, 0) : nullptr;
    if (!db || (ref & 0xffffff) >= at<uint32_t>(db, 0x2c)) return nullptr;
    void* o = at<void*>(at<char*>(db, 0x20) + (ref & 0xffffff) * 16, 8);
    return o && at<uint32_t>(o, id_off) == ref ? o : nullptr;
}
const void* title(uint32_t ref) {
    const void* t = by_ref("__ZN7TPdxRefI12CLandedTitleE10_pDatabaseE", ref, 0x10);
    return t && at<uint32_t>(t, 0x14) == 0x4c616e64 ? t : nullptr;
}
Localize g_loc_title, g_loc_prov;
Center g_center;
std::string tname(const void* t) {
    if (!t) return "none";
    static const char e[] = "[TITLE.GetNameNoTooltip]";
    View v{e, (int)sizeof e - 1, 0};
    return take(g_loc_title(&v, nullptr, "TITLE", &t));
}
std::string pname(const void* p) {
    if (!p) return "?";
    static const char e[] = "[PROVINCE.GetNameNoTooltip]";
    View v{e, (int)sizeof e - 1, 0};
    return take(g_loc_prov(&v, nullptr, "PROVINCE", &p));
}
int tier(const void* t) { return at<int>(at<void*>(t, 0x50), 0x5c); }
void* province(int id) {
    auto gsp = (void**)S->sym("_g_CurrentGameState");
    char* pm = at<char*>(gsp ? at<void*>(gsp, 0) : nullptr, 0x88);
    if (!pm) return nullptr;
    pm += 0x4118;
    if (id < 1 || id >= at<int>(pm, 0x34)) return nullptr;
    void* p = at<void*>(at<void**>(pm, 0x28), id * 8);
    return at<uint32_t>(p, 0xafc) == 0x50726f76 ? p : nullptr;
}
std::vector<uint32_t> refs(const void* base, size_t arr, size_t cnt, int cap = 64) {
    std::vector<uint32_t> out;
    char* a = at<char*>(base, arr);
    int n = at<int>(base, cnt);
    for (int i = 0; i < n && i < cap; ++i) out.push_back(at<uint32_t>(a, i * 4));
    return out;
}

void tree(void* sink, int id) {
    void* p = province(id);
    if (!p) { S->out(sink, "no province %d\n", id); return; }
    void* cd = at<void*>(p, 0xae8);
    S->out(sink, "%d %s; county data %p tag %s\n", id, pname(p).c_str(), cd, at<uint32_t>(cd, 0x3f8) == 0x436f4461 ? "CoDa" : "?");
    const void* county = title(at<uint32_t>(cd, 0x18));
    char* nb = at<char*>(cd, 0x40);
    int nn = at<int>(cd, 0x4c);
    S->out(sink, "county %s: %d neighbouring counties:", tname(county).c_str(), nn);
    for (int i = 0; i < nn && i < 30; ++i) S->out(sink, " %s;", tname(title(at<uint32_t>(at<void*>(nb, i * 8), 0x18))).c_str());
    S->out(sink, "\n  bordering provinces outside the county: %d; bordering water: %d:", at<int>(cd, 0x6c), at<int>(cd, 0x84));
    char* wa = at<char*>(cd, 0x78);
    for (int i = 0; i < at<int>(cd, 0x84) && i < 10; ++i) S->out(sink, " %s;", pname(at<void*>(wa, i * 8)).c_str());
    S->out(sink, "\nde jure, up (tier, name, centre):\n");
    for (const void* t = title(at<uint32_t>(p, 0x998)); t; t = title(at<uint32_t>(t, 0x148))) {
        Pixel24 c = g_center(t);
        S->out(sink, "  %d %s at (%d, %d); %d de jure vassals\n", tier(t), tname(t).c_str(), c.x, c.y, at<int>(t, 0x15c));
        if (tier(t) == 3) {
            S->out(sink, "    children:");
            for (uint32_t r : refs(t, 0x150, 0x15c)) S->out(sink, " %s;", tname(title(r)).c_str());
            S->out(sink, "\n");
        }
    }
    S->out(sink, "de facto, up from the county:\n");
    int guard = 0;
    for (const void* t = county; t && guard++ < 8; t = title(at<uint32_t>(t, 0x128))) {
        S->out(sink, "  %d %s; %d de facto vassal titles:", tier(t), tname(t).c_str(), at<int>(t, 0x13c));
        for (uint32_t r : refs(t, 0x130, 0x13c, 12)) S->out(sink, " %s;", tname(title(r)).c_str());
        S->out(sink, "\n");
    }
    const void* holder = by_ref("__ZN7TPdxRefI10CCharacterE10_pDatabaseE", at<uint32_t>(county, 0x168), 0x18);
    void* landed = at<void*>(holder, 0x1a8);
    S->out(sink, "county holder %p (%s); held titles %d:", holder, holder && at<uint32_t>(holder, 0x1c) == 0x43686172 ? "Char" : "?",
           at<int>(landed, 0x204));
    for (uint32_t r : refs(landed, 0x1f8, 0x204, 16)) S->out(sink, " %s;", tname(title(r)).c_str());
    S->out(sink, "\n  vassal contracts %d, tributaries %d\n", at<int>(landed, 0x23c), at<int>(landed, 0x26c));
    auto gsp = (void**)S->sym("_g_CurrentGameState");
    char* mgr = at<char*>(at<void*>(gsp, 0), 0x88) + 0x7000;
    S->out(sink, "titles per tier:");
    for (int t = 0; t <= 6; ++t) S->out(sink, " %d:%d", t, at<int>(mgr, 0x40 + t * 0x18 + 0xc));
    S->out(sink, "\n");
}

void regions(void* sink, const std::string& list) {
    for (size_t i = 0; i < list.size();) {
        size_t j = list.find(',', i);
        int id = atoi(list.substr(i, j == std::string::npos ? std::string::npos : j - i).c_str());
        void* p = province(id);
        void* tpl = at<void*>(p, 8);
        S->out(sink, "%d %s: %d regions:", id, pname(p).c_str(), at<int>(tpl, 0xc4));
        char* a = at<char*>(tpl, 0xb8);
        for (int k = 0; k < at<int>(tpl, 0xc4) && k < 40; ++k) S->out(sink, " %s;", game::str(S, (const char*)at<void*>(a, k * 8) + 0x10).c_str());
        S->out(sink, "\n");
        if (j == std::string::npos) break;
        i = j + 1;
    }
}

void fog(void* sink) {
    auto access = (void* (*)())S->sym("__ZN12CApplication17AccessInstancePtrEv");
    void* app = access ? access() : nullptr;
    void* mg = at<void*>(app, 0x870);
    void* fw = at<void*>(mg, 0x290);
    S->out(sink, "map graphics %s, fog %s\n", game::class_of(S, mg).c_str(), game::class_of(S, fw).c_str());
    if (game::class_of(S, fw) != "CFogOfWarGraphics") return;
    uint8_t* lv = at<uint8_t*>(fw, 0x98);
    int n = at<int>(fw, 0xa4);
    std::map<int, int> hist;
    for (int i = 0; i < n; ++i) hist[at<uint8_t>(lv, i)]++;
    S->out(sink, "%d county levels:", n);
    for (auto& [v, c] : hist) S->out(sink, " level %d x%d;", v, c);
    S->out(sink, "\n");
    for (int id : {45, 50, 28, 1527, 730}) {
        void* p = province(id);
        int idx = at<int>(p, 0xaf4);
        S->out(sink, "  %d %s: index %d level %d\n", id, pname(p).c_str(), idx, idx >= 0 && idx < n ? at<uint8_t>(lv, idx) : -1);
    }
    auto dbp = (void**)S->sym("__ZN7TPdxRefI5CUnitE10_pDatabaseE");
    void* db = at<void*>(dbp, 0);
    int slots = at<int>(db, 0x2c);
    S->out(sink, "armies:\n");
    for (int i = 0; i < slots; ++i) {
        void* u = at<void*>(at<char*>(db, 0x20) + i * 16, 8);
        if (!u || at<uint32_t>(u, 0x14) != 0x556e6974) continue;
        void* where = at<void*>(u, 0x20);
        int idx = at<int>(where, 0xaf4);
        int level = idx >= 0 && idx < n ? at<uint8_t>(lv, idx) : -1;
        S->out(sink, "  %s in %s (level %d)\n", level > 0 ? "VISIBLE" : "hidden ", pname(where).c_str(), level);
    }
}

void river(void* sink, int x, int y) {
    auto mapp = (void**)S->sym("__ZN10CJominiMap11_pJominiMapE");
    void* rd = at<void*>(at<void*>(mapp, 0), 0x1d8);
    int h = at<int>(rd, 0), w = at<int>(rd, 4);
    uint8_t* px = at<uint8_t*>(rd, 8);
    S->out(sink, "river image %dx%d (%d)\n", w, h, at<int>(rd, 0x14));
    if (!px || x < 0 || x >= w || y < 0 || y >= h) return;
    for (int row : {y, h - 1 - y}) {
        S->out(sink, "  row %d, columns %d..%d:", row, x - 10, x + 10);
        for (int c = x - 10; c <= x + 10; ++c) S->out(sink, " %d", at<uint8_t>(px, (size_t)row * w + c));
        S->out(sink, "\n");
    }
}

void modes(void* sink) {
    auto dbp = (void**)S->sym("__ZN21CAbstractGameDatabaseI16CMapModeDatabaseE10_pInstanceE");
    void* db = at<void*>(dbp, 0);
    int n = at<int>(db, 0x94);
    char* arr = at<char*>(db, 0x88);
    S->out(sink, "%d map modes:", n);
    for (int i = 0; i < n && i < 100; ++i) S->out(sink, " %s", game::str(S, (const char*)at<void*>(arr, i * 8) + 0x10).c_str());
    auto access = (void* (*)())S->sym("__Z35AccessCurrentIngameInterfaceHandlerv");
    void* h = access ? access() : nullptr;
    S->out(sink, "\ncurrent: %s\n", game::str(S, (const char*)at<void*>(h, 0x6d8) + 0x10).c_str());
}
}  // namespace

extern "C" void probe_run(const Services* sv, void* sink) {
    S = sv;
    auto lock_ctor = (LockCtor)sv->sym("__ZN20CScopedGameStateLockC1E16EGameStateAccessPKc");
    auto lock_dtor = (LockDtor)sv->sym("__ZN20CScopedGameStateLockD1Ev");
    g_loc_title = (Localize)sv->sym(
        "__Z17PdxDataLocalizeExIJRA6_KcRPK12CLandedTitleEE7CStringRK14CPdxStringViewP39CPdxDataFactoryMissingStatementCallbackDpOT_");
    g_loc_prov = (Localize)sv->sym(
        "__Z17PdxDataLocalizeExIJRA9_KcRPK9CProvinceEE7CStringRK14CPdxStringViewP39CPdxDataFactoryMissingStatementCallbackDpOT_");
    g_center = (Center)sv->sym("__ZNK12CLandedTitle15GetDejureCenterEv");
    if (!lock_ctor || !lock_dtor || !g_loc_title || !g_loc_prov || !g_center) { sv->out(sink, "missing a symbol\n"); return; }
    std::string arg = sv->arg;
    alignas(16) unsigned char lock[0x48];
    lock_ctor(lock, 1, "ck3access geo");
    if (arg.rfind("tree:", 0) == 0) tree(sink, atoi(arg.c_str() + 5));
    else if (arg.rfind("regions:", 0) == 0) regions(sink, arg.substr(8));
    else if (arg == "fog") fog(sink);
    else if (arg.rfind("river:", 0) == 0) { int x = 0, y = 0; sscanf(arg.c_str() + 6, "%d,%d", &x, &y); river(sink, x, y); }
    else if (arg == "modes") modes(sink);
    else sv->out(sink, "arg=tree:ID | regions:ID,ID | fog | river:X,Y | modes\n");
    lock_dtor(lock);
}
