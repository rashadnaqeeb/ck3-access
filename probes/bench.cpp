// What a whole-map scan costs, under the game-state lock (research; Mac arm64, game 1.21.0 only).
//   /probe?name=bench     times: a direct read of every province's culture; contiguous culture clusters over the
//                         adjacency; the text engine naming cultures; the hover tooltip for many provinces
// Direct reads dereference the game's memory as the core would (the probe runs under the loader's fault guard).
// Offsets (read whole 2026-11-19): CProvince+0xae8 CCountyData* [CProvince::GetCountyData]; CCountyData+0x398 the
// culture ref [CCountyData::GetCulture]; the rest as in probes/map.cpp and probes/prov.cpp.
#include "game.h"
#include <chrono>
#include <cstdio>
#include <numeric>
#include <unordered_map>
#include <vector>

namespace {
struct RetStr { unsigned char b[24]; };
struct RetPair { RetStr text, hint; };
struct View { const char* p; int n; uint8_t flag; };
using LockCtor = void (*)(void*, int, const char*);
using LockDtor = void (*)(void*);
using Localize = RetStr (*)(const View*, void*, const char*, const void**);
using Tooltip = RetPair (*)(const void*, bool, bool, bool);
using Clock = std::chrono::steady_clock;
double ms(Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }
void drop(RetStr& r) { if (r.b[23] & 0x80) { void* p; memcpy(&p, r.b, 8); ::operator delete(p); } }
int find(std::vector<int>& p, int x) { while (p[x] != x) x = p[x] = p[p[x]]; return x; }
}  // namespace

extern "C" void probe_run(const Services* sv, void* sink) {
    auto lock_ctor = (LockCtor)sv->sym("__ZN20CScopedGameStateLockC1E16EGameStateAccessPKc");
    auto lock_dtor = (LockDtor)sv->sym("__ZN20CScopedGameStateLockD1Ev");
    auto loc_prov = (Localize)sv->sym(
        "__Z17PdxDataLocalizeExIJRA9_KcRPK9CProvinceEE7CStringRK14CPdxStringViewP39CPdxDataFactoryMissingStatementCallbackDpOT_");
    auto tooltip = (Tooltip)sv->sym("__ZN18NProvinceInterface18GetProvinceTooltipERK9CProvincebbb");
    auto gsp = (void**)sv->sym("_g_CurrentGameState");
    auto mapp = (void**)sv->sym("__ZN10CJominiMap11_pJominiMapE");
    if (!lock_ctor || !lock_dtor || !loc_prov || !tooltip || !gsp || !mapp) { sv->out(sink, "missing a symbol\n"); return; }

    alignas(16) unsigned char lock[0x48];
    auto t0 = Clock::now();
    lock_ctor(lock, 1, "ck3access bench");
    auto t1 = Clock::now();

    char* pm = *(char**)((char*)*gsp + 0x88) + 0x4118;
    void** provs = *(void***)(pm + 0x28);
    const int n = *(int*)(pm + 0x34);
    void** tpl = *(void***)((char*)*mapp + 0x258);

    // 1. every province's culture ref (land with a county only)
    std::vector<uint32_t> culture(n, 0xffffffffu);
    for (int id = 1; id < n; ++id) {
        char* t = (char*)tpl[id];
        if (!t || !t[0x1b] || t[0x1c]) continue;                 // land, not impassable
        char* cd = *(char**)((char*)provs[id] + 0xae8);
        if (cd) culture[id] = *(uint32_t*)(cd + 0x398);
    }
    auto t2 = Clock::now();

    // 2. contiguous clusters of one culture over the adjacency
    std::vector<int> parent(n);
    std::iota(parent.begin(), parent.end(), 0);
    for (int id = 1; id < n; ++id) {
        if (culture[id] == 0xffffffffu) continue;
        char* t = (char*)tpl[id];
        char* adj = *(char**)(t + 0x48);
        int na = *(int*)(t + 0x54);
        for (int k = 0; k < na; ++k) {
            int nb = *(int*)(adj + k * 0x30 + 4);
            if (nb > 0 && nb < n && culture[nb] == culture[id]) parent[find(parent, nb)] = find(parent, id);
        }
    }
    int clusters = 0, land = 0;
    std::unordered_map<uint32_t, int> cultures;
    for (int id = 1; id < n; ++id) {
        if (culture[id] == 0xffffffffu) continue;
        ++land;
        cultures[culture[id]]++;
        if (find(parent, id) == id) ++clusters;
    }
    auto t3 = Clock::now();

    // 3. the text engine: one culture name per province for 1000 provinces
    static const char e[] = "[PROVINCE.GetCounty.GetCulture.GetNameNoTooltip]";
    View v{e, (int)sizeof e - 1, 0};
    int named = 0;
    std::string sample;
    for (int id = 1; id < n && named < 1000; ++id) {
        if (culture[id] == 0xffffffffu) continue;
        const void* p = provs[id];
        RetStr r = loc_prov(&v, nullptr, "PROVINCE", &p);
        if (named == 0) sample = game::str(sv, r.b);
        drop(r);
        ++named;
    }
    auto t4 = Clock::now();

    // 4. the hover tooltip for 300 provinces
    int tips = 0;
    for (int id = 1; id < n && tips < 300; ++id) {
        if (culture[id] == 0xffffffffu) continue;
        RetPair r = tooltip(provs[id], false, false, true);
        drop(r.text);
        drop(r.hint);
        ++tips;
    }
    auto t5 = Clock::now();
    lock_dtor(lock);

    sv->out(sink, "lock %.3f ms\n", ms(t0, t1));
    sv->out(sink, "direct culture read, %d provinces (%d land): %.3f ms\n", n - 1, land, ms(t1, t2));
    sv->out(sink, "culture clusters: %d cultures in %d contiguous clusters: %.3f ms\n", (int)cultures.size(), clusters, ms(t2, t3));
    sv->out(sink, "text engine, %d culture names: %.3f ms (%.1f us each; first: %s)\n", named, ms(t3, t4),
            1000.0 * ms(t3, t4) / (named ? named : 1), sample.c_str());
    sv->out(sink, "hover tooltip, %d provinces: %.3f ms (%.1f us each)\n", tips, ms(t4, t5), 1000.0 * ms(t4, t5) / (tips ? tips : 1));
}
