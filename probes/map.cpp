// The simulation's provinces and titles, read live (research; Mac arm64, game 1.21.0 only).
//   /probe?name=map                 a default sample (Limerick 45, Emly 50, Cork 53)
//   /probe?name=map&arg=45,50,1000  those province ids
// For each province: its name, terrain, its map template and neighbours, and its barony's de jure chain to the top.
// Run with the game PAUSED: it reads the simulation's data outside the game-state lock (the session thread writes
// it during a day's tick). Offsets and where each was read (static, 2026-11-19):
//   _g_CurrentGameState                       CGameState*            [GetBestNeighbourSelection +0xe8]
//   CGameState+0x88, then +0x4118              CProvinceManager       [CGameState::GetProvinceManager]
//   CProvinceManager+0x28 CProvince**, +0x34 count (ids 1..count-1)   [CProvinceManager::GetProvince(int)]
//   CProvince+0x18 its province template; template+0xb0 CTerrainType*  [CProvince::GetTerrainType]
//   CProvince+0x998 barony title ref (24-bit index, -1 none)           [CProvince::GetNameNoTooltip]
//   CJominiMap::_pJominiMap +0x258 template* by id; template+0x24 id, +0x48 adjacency array (0x30 each, +4 the
//     neighbour's id, +0 its EAdjacencyType: 0 normal 1 strait 2 river 3 river_large 4 impassable, +8 the
//     province crossed), +0x54 its count   [GetBestNeighbourSelection, SetAdjacency, AdjacencyToString]
//   TPdxRef<CLandedTitle>::_pDatabase: +0x20 entries (16 bytes, title* at +8), +0x2c count; a title's id at
//     +0x10 must equal the ref, +0x14 is 'Land'                        [CLandedTitle::GetDeJureLiegeOfTier]
//   CLandedTitle+0x148 de jure liege ref; +0x50 template: +0x10 key CString, +0x5c tier   [GetDeJureLiegeOfTier,
//     GetKey, GetTier]
#include "game.h"
#include <cstdio>
#include <vector>

namespace {
struct RetStr { unsigned char b[24]; };   // a CString returned through x8 (24 bytes: indirect on arm64)
using ProvName = RetStr (*)(const void*);
using TerrainName = RetStr (*)(const void*);
using TitleName = RetStr (*)(const void*, uint64_t);

std::string take(const Services* sv, RetStr r) {
    std::string s = game::str(sv, r.b);
    if (r.b[23] & 0x80) { void* p; memcpy(&p, r.b, 8); ::operator delete(p); }
    return s;
}

template <class T> T at(const Services* sv, const void* base, size_t off) {
    T v{};
    if (base) game::rd(sv, base, off, &v);
    return v;
}

const void* title_by_ref(const Services* sv, uint32_t ref) {
    if (ref == 0xffffffffu) return nullptr;
    auto dbp = (void**)sv->sym("__ZN7TPdxRefI12CLandedTitleE10_pDatabaseE");
    void* db = dbp ? at<void*>(sv, dbp, 0) : nullptr;
    if (!db) return nullptr;
    uint32_t idx = ref & 0xffffff;
    if (idx >= at<uint32_t>(sv, db, 0x2c)) return nullptr;
    char* entries = at<char*>(sv, db, 0x20);
    void* t = at<void*>(sv, entries + idx * 16, 8);
    if (!t || at<uint32_t>(sv, t, 0x10) != ref || at<uint32_t>(sv, t, 0x14) != 0x4c616e64) return nullptr;
    return t;
}
}  // namespace

extern "C" void probe_run(const Services* sv, void* sink) {
    auto gsp = (void**)sv->sym("_g_CurrentGameState");
    auto mapp = (void**)sv->sym("__ZN10CJominiMap11_pJominiMapE");
    auto prov_name = (ProvName)sv->sym("__ZNK9CProvince16GetNameNoTooltipEv");
    auto terrain_name = (TerrainName)sv->sym("__ZNK12CTerrainType16GetNameNoTooltipEv");
    auto title_name = (TitleName)sv->sym(
        "__ZNK12CLandedTitle7GetNameE25CSimpleBitMaskWithDefaultIN16NLandedTitleName12ENameOptionsELS2_5EE");
    void* gs = gsp ? at<void*>(sv, gsp, 0) : nullptr;
    void* map = mapp ? at<void*>(sv, mapp, 0) : nullptr;
    sv->out(sink, "game state %p, jomini map %p\n", gs, map);
    if (!gs || !map || !prov_name || !terrain_name || !title_name) { sv->out(sink, "missing a symbol or object\n"); return; }
    char* pm = at<char*>(sv, gs, 0x88);
    if (!pm) { sv->out(sink, "no province manager\n"); return; }
    pm += 0x4118;
    void** provs = at<void**>(sv, pm, 0x28);
    int count = at<int>(sv, pm, 0x34);
    void** templates = at<void**>(sv, map, 0x258);
    sv->out(sink, "provinces: %d slots (ids 1..%d)\n", count, count - 1);

    std::vector<int> ids;
    std::string arg = sv->arg;
    if (arg.empty()) arg = "45,50,53";
    for (size_t i = 0; i < arg.size();) {
        size_t j = arg.find(',', i);
        ids.push_back(atoi(arg.substr(i, j == std::string::npos ? std::string::npos : j - i).c_str()));
        if (j == std::string::npos) break;
        i = j + 1;
    }
    auto name_of = [&](int id) -> std::string {
        if (id < 1 || id >= count) return "?";
        void* p = at<void*>(sv, provs, id * 8);
        return p ? game::one_line(take(sv, prov_name(p))) : "?";
    };
    for (int id : ids) {
        if (id < 1 || id >= count) { sv->out(sink, "\n%d: out of range\n", id); continue; }
        void* p = at<void*>(sv, provs, id * 8);
        void* tpl = at<void*>(sv, p, 0x18);
        void* jt = at<void*>(sv, templates, id * 8);
        void* terrain = at<void*>(sv, tpl, 0xb0);
        sv->out(sink, "\n%d: %s (CProvince %p, +8 %p, +0x18 %p; map template %p id %d, flags 1b=%d 1c=%d)\n", id,
                name_of(id).c_str(), p, at<void*>(sv, p, 8), tpl, jt, at<int>(sv, jt, 0x24), at<uint8_t>(sv, jt, 0x1b),
                at<uint8_t>(sv, jt, 0x1c));
        sv->out(sink, "  terrain: %s\n", terrain ? game::one_line(take(sv, terrain_name(terrain))).c_str() : "?");
        // +0x18 coastal, 19 lake, 1a island, 1b land, 1c impassable, 1d sea, 1e river province, 1f riverside,
        // 20 lakeside (static reading of the is_* triggers, 2026-11-19); +0x40 the port's sea zone
        sv->out(sink, "  bytes 18..20:");
        for (int b = 0x18; b <= 0x20; ++b) sv->out(sink, " %d", at<uint8_t>(sv, jt, b));
        sv->out(sink, "; port sea zone %d\n", at<int>(sv, jt, 0x40));
        char* adj = at<char*>(sv, jt, 0x48);
        int nadj = at<int>(sv, jt, 0x54);
        sv->out(sink, "  %d neighbours:", nadj);
        for (int k = 0; k < nadj && k < 40; ++k) {
            int nid = at<int>(sv, adj + k * 0x30, 4);
            int through = at<int>(sv, adj + k * 0x30, 8);   // +8 the province crossed   [SetAdjacency]
            sv->out(sink, " %d %s (type %d", nid, name_of(nid).c_str(), at<int>(sv, adj + k * 0x30, 0));
            if (through > 0) sv->out(sink, " through %d %s", through, name_of(through).c_str());
            sv->out(sink, ");");
        }
        sv->out(sink, "\n");
        const void* t = title_by_ref(sv, at<uint32_t>(sv, p, 0x998));
        for (int depth = 0; t && depth < 8; ++depth) {
            const void* tt = at<void*>(sv, t, 0x50);
            sv->out(sink, "  %*stier %d %s: %s\n", depth * 2, "", at<int>(sv, tt, 0x5c),
                    game::str(sv, (const char*)tt + 0x10).c_str(), game::one_line(take(sv, title_name(t, 0))).c_str());
            t = title_by_ref(sv, at<uint32_t>(sv, t, 0x148));
        }
    }
}
