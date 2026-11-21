// The map browser's facts, checked live (research; Mac arm64, game 1.21.0 only). Game PAUSED.
//   /probe?name=mapview&arg=mode          the handler's GUI mode (+0x58), the map mode, the camera's step, the selection
//   /probe?name=mapview&arg=defines       the movement defines the days come from
//   /probe?name=mapview&arg=cost:45       every adjacency of 45 with its stored cost and the days at base speed
//   /probe?name=mapview&arg=tip:45,3      the game's de jure title tooltip for 45's title of tier 3, and its capital
//   /probe?name=mapview&arg=frame:45,5    CIngameInterfaceHandler::PanCameraToTitle(that title, true), then the camera
// Static readings of 2026-11-21 (the research agents; scratchpad research_*.md, to go into docs/game-facts.md):
//   handler+0x58 GUI mode (3 the plain map), written only by SetGUIMode; +0x738 -> +0x58 the CSelection (items of 12
//     bytes at +0x58, count +0x64; byte 0 the type, 0 a unit; +4 the id)    [SetGUIMode, CSelectionItem::GetUnit]
//   template adjacency entry (0x30): +0 type, +4 neighbour, +8 crossed, +0x10 cost (CFixedPoint int64, 1.0 = 100000)
//     [CProvinceTemplate::ProcessProvinceNeighbour]; template +0x1b land, +0x1c impassable, +0x1d sea, +0x1e river
//   CPathfinder::GetMovementCost: land->land cost/landSpeed, water->water cost/waterSpeed, land->water EMBARK_COST,
//     water->land DISEMBARK_COST; NDefines::NArmy::MOVEMENT_SPEED, NFleet::FLEET_SPEED, NPathFinding::EMBARK_COST /
//     DISEMBARK_COST are CFixedPoint int64
//   NLandedTitle::GetTitleDejureTooltip(CLandedTitle const*): static, x0, one CString through x8 (read whole here)
//   CIngameInterfaceHandler::PanCameraToTitle(CLandedTitle const*, bool force): member; frames the de jure area and,
//     with force, ZoomToStep(the step by extent) (read for its calls here; whole by the agent)
//   CLandedTitle+0x124 the preferred capital county ref                        [GetPreferredCapitalCounty]
#include "game.h"
#include <cstdio>
#include <vector>

namespace {
struct RetStr { unsigned char b[24]; };
struct View { const char* p; int n; uint8_t flag; };
using LockCtor = void (*)(void*, int, const char*);
using LockDtor = void (*)(void*);
using Localize = RetStr (*)(const View*, void*, const char*, const void**);
using TitleTip = RetStr (*)(const void*);
using PanTitle = void (*)(void*, const void*, bool);

const Services* S;
template <class T> T at(const void* base, size_t off) {
    T v{};
    if (base) game::rd(S, base, off, &v);
    return v;
}
std::string take(RetStr r) {
    std::string s = game::str(S, r.b, 4000);
    if (r.b[23] & 0x80) { void* p; memcpy(&p, r.b, 8); ::operator delete(p); }
    return game::one_line(s);
}
const void* title(uint32_t ref) {
    if (ref == 0xffffffffu) return nullptr;
    auto dbp = (void**)S->sym("__ZN7TPdxRefI12CLandedTitleE10_pDatabaseE");
    void* db = dbp ? at<void*>(dbp, 0) : nullptr;
    if (!db || (ref & 0xffffff) >= at<uint32_t>(db, 0x2c)) return nullptr;
    void* o = at<void*>(at<char*>(db, 0x20) + (ref & 0xffffff) * 16, 8);
    return o && at<uint32_t>(o, 0x10) == ref && at<uint32_t>(o, 0x14) == 0x4c616e64 ? o : nullptr;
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
void* templ(int id) {
    auto mapp = (void**)S->sym("__ZN10CJominiMap11_pJominiMapE");
    void* map = mapp ? at<void*>(mapp, 0) : nullptr;
    return at<void*>(at<void**>(map, 0x258), id * 8);
}
Localize g_loc_title, g_loc_prov;
std::string tname(const void* t) {
    if (!t) return "none";
    static const char e[] = "[TITLE.GetNameNoTooltip]";
    View v{e, (int)sizeof e - 1, 0};
    return take(g_loc_title(&v, nullptr, "TITLE", &t));
}
std::string pname(int id) {
    const void* p = province(id);
    if (!p) return "?";
    static const char e[] = "[PROVINCE.GetNameNoTooltip]";
    View v{e, (int)sizeof e - 1, 0};
    return take(g_loc_prov(&v, nullptr, "PROVINCE", &p));
}
double fixed(const char* sym) {
    auto p = (int64_t*)S->sym(sym);
    return p ? at<int64_t>(p, 0) / 100000.0 : -1;
}
const void* title_of_tier(int id, int want) {
    const void* t = title(at<uint32_t>(province(id), 0x998));
    while (t && tier(t) < want) t = title(at<uint32_t>(t, 0x148));
    return t;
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
    auto tip = (TitleTip)sv->sym("__ZN12NLandedTitle21GetTitleDejureTooltipEPK12CLandedTitle");
    auto pan = (PanTitle)sv->sym("__ZN23CIngameInterfaceHandler16PanCameraToTitleEPK12CLandedTitleb");
    auto access = (void* (*)())sv->sym("__Z35AccessCurrentIngameInterfaceHandlerv");
    if (!lock_ctor || !lock_dtor || !g_loc_title || !g_loc_prov || !tip || !pan || !access) {
        sv->out(sink, "missing a symbol\n");
        return;
    }
    void* h = access();
    if (!h) { sv->out(sink, "not in a game\n"); return; }
    std::string arg = sv->arg;
    int id = 0, want = 0;
    size_t colon = arg.find(':');
    if (colon != std::string::npos) sscanf(arg.c_str() + colon + 1, "%d,%d", &id, &want);
    std::string cmd = arg.substr(0, colon);

    alignas(16) unsigned char lock[0x48];
    lock_ctor(lock, 1, "ck3access probe");
    if (cmd == "mode") {
        void* mm = at<void*>(h, 0x6d8);
        void* cam = at<void*>(h, 0x6c8);
        char* sel = at<char*>(h, 0x738);
        int n = at<int>(sel, 0x58 + 0xc);
        sv->out(sink, "gui mode %u; map mode %s; camera step %d; selection %d item(s):", at<uint32_t>(h, 0x58),
                mm ? game::str(sv, (char*)mm + 0x10).c_str() : "?", at<int>(cam, 0x744), n);
        char* items = at<char*>(sel, 0x58);
        for (int i = 0; i < n && i < 16; ++i)
            sv->out(sink, " (type %d id %d)", at<uint8_t>(items + i * 12, 0), at<int>(items + i * 12, 4));
        sv->out(sink, "\n");
    } else if (cmd == "defines") {
        sv->out(sink, "MOVEMENT_SPEED %.3f FLEET_SPEED %.3f EMBARK_COST %.3f DISEMBARK_COST %.3f RETREAT %.3f\n",
                fixed("__ZN8NDefines5NArmy14MOVEMENT_SPEEDE"), fixed("__ZN8NDefines6NFleet11FLEET_SPEEDE"),
                fixed("__ZN8NDefines12NPathFinding11EMBARK_COSTE"), fixed("__ZN8NDefines12NPathFinding14DISEMBARK_COSTE"),
                fixed("__ZN8NDefines5NArmy22MOVEMENT_SPEED_RETREATE"));
    } else if (cmd == "cost") {
        double land = fixed("__ZN8NDefines5NArmy14MOVEMENT_SPEEDE"), sea = fixed("__ZN8NDefines6NFleet11FLEET_SPEEDE");
        double emb = fixed("__ZN8NDefines12NPathFinding11EMBARK_COSTE"), dis = fixed("__ZN8NDefines12NPathFinding14DISEMBARK_COSTE");
        void* t = templ(id);
        auto water = [](void* tp) { return at<uint8_t>(tp, 0x1d) || at<uint8_t>(tp, 0x1e); };
        auto island = [](void* tp) { return at<uint8_t>(tp, 0x1b); };
        sv->out(sink, "%d %s: land %d sea %d river %d impassable %d; centre (%d, %d)\n", id, pname(id).c_str(),
                at<uint8_t>(t, 0x1b), at<uint8_t>(t, 0x1d), at<uint8_t>(t, 0x1e), at<uint8_t>(t, 0x1c), at<int>(t, 8),
                at<int>(t, 0xc));
        char* adj = at<char*>(t, 0x48);
        int n = at<int>(t, 0x54);
        for (int k = 0; k < n && k < 40; ++k) {
            char* e = adj + k * 0x30;
            int nid = at<int>(e, 4);
            void* nt = templ(nid);
            double cost = at<int64_t>(e, 0x10) / 100000.0, days;
            if (island(t) && water(nt)) days = emb;
            else if (water(t) && island(nt)) days = dis;
            else if (water(t)) days = cost / sea;
            else days = cost / land;
            sv->out(sink, "  %d %s: type %d cost %.3f days %.2f%s; centre (%d, %d)\n", nid, pname(nid).c_str(),
                    at<int>(e, 0), cost, days, at<uint8_t>(nt, 0x1c) ? " IMPASSABLE" : "", at<int>(nt, 8), at<int>(nt, 0xc));
        }
    } else if (cmd == "tip" || cmd == "frame") {
        const void* t = title_of_tier(id, want);
        if (!t) {
            sv->out(sink, "no title of tier %d above %d\n", want, id);
        } else if (cmd == "tip") {
            sv->out(sink, "%s (tier %d): %s\n", tname(t).c_str(), tier(t), take(tip(t)).c_str());
            const void* cap = title(at<uint32_t>(t, 0x124));
            sv->out(sink, "preferred capital county: %s; de jure vassals %d, [0] %s\n", tname(cap).c_str(),
                    at<int>(t, 0x15c), tname(title(at<uint32_t>(at<char*>(t, 0x150), 0))).c_str());
        } else {
            pan(h, t, true);
            void* cam = at<void*>(h, 0x6c8);
            sv->out(sink, "PanCameraToTitle(%s, true): camera step %d, target (%.0f, %.0f)\n", tname(t).c_str(),
                    at<int>(cam, 0x744), at<float>(cam, 0x728), at<float>(cam, 0x730));
        }
    } else if (cmd == "select") {
        // CIngameInterfaceHandler::SelectUnit(TPdxRef<CUnit>, bool add): member, w1 the unit id, w2 add
        auto sel = (void (*)(void*, uint32_t, bool))sv->sym("__ZN23CIngameInterfaceHandler10SelectUnitE7TPdxRefI5CUnitEb");
        if (sel) sel(h, (uint32_t)id, false);
        sv->out(sink, "SelectUnit(%d)\n", id);
    } else if (cmd == "move") {
        // SSelectedMovementInfo at handler+0x16a60; CalcForProvince member (x0 struct, x1 province); then
        // BuildMovementTooltip const, two CStrings through x8 (text, hint); then restore for the hovered province.
        struct Pair { RetStr text, hint; };
        auto calc = (void (*)(void*, const void*))sv->sym("__ZN21SSelectedMovementInfo15CalcForProvinceERK9CProvince");
        auto build = (Pair (*)(const void*))sv->sym("__ZNK21SSelectedMovementInfo20BuildMovementTooltipEv");
        const void* p = province(id);
        if (!calc || !build || !p) { sv->out(sink, "missing\n"); lock_dtor(lock); return; }
        char* info = (char*)h + 0x16a60;
        calc(info, p);
        sv->out(sink, "armies %d, no path %d, embark %d, attack %d, attrition %d, some path %d\n", at<int>(info, 0x18),
                at<int>(info, 0x1c), at<uint8_t>(info, 0x20), at<uint8_t>(info, 0x21), at<uint8_t>(info, 0x22),
                at<uint8_t>(info, 0x23));
        Pair r = build(info);
        sv->out(sink, "text: %s\nhint: %s\n", take(r.text).c_str(), take(r.hint).c_str());
        const void* hov = province(at<int>(h, 0x704));
        if (hov) calc(info, hov);
    } else if (cmd == "order") {
        // OnRightMouseUp's order path per selected unit (scratchpad research_calls.md section 2), want: 1 append, 2 no gather
        auto lookup = (void* (*)(const uint32_t*))sv->sym("__ZNK7TPdxRefI5CUnitE6LookupEv");
        auto ai = (bool (*)(const void*))sv->sym("__ZNK5CUnit25IsControlledByCompanionAIEv");
        auto otype = (int (*)(const void*, const void*, int))sv->sym(
            "__ZN16CMoveUnitCommand22CalculateUnitOrderTypeERK5CUnitRK9CProvinceNS_11EArmyOptionE");
        auto can = (bool (*)(const void*, int))sv->sym("__ZNK5CUnit15CanGetMoveOrderE14EUnitOrderType");
        auto ctor = (void (*)(void*, int, uint32_t, int, int, int, int))sv->sym(
            "__ZN16CMoveUnitCommandC1EN13NGameCommands9EValidForE7TPdxRefI5CUnitEi14EUnitOrderType13EPathfindTypeNS_16EGatheringOptionE");
        auto post = (void (*)(const void*, uint32_t, const char*))sv->sym(
            "__ZN8NSession11PostCommandI16CMoveUnitCommandEEvRK20CJominiCommandHelperIT_E14CSimpleBitMaskI30EJominiSessionPostCommandFlagsEPKc");
        auto dtor = (void (*)(void*))sv->sym("__ZN16CMoveUnitCommandD1Ev");
        const void* p = province(id);
        sv->out(sink, "symbols: lookup %p ai %p type %p can %p ctor %p post %p dtor %p\n", (void*)lookup, (void*)ai,
                (void*)otype, (void*)can, (void*)ctor, (void*)post, (void*)dtor);
        if (lookup && ai && otype && can && ctor && post && p && at<uint32_t>(h, 0x58) == 3) {
            char* sel = at<char*>(h, 0x738);
            char* items = at<char*>(sel, 0x58);
            int n = at<int>(sel, 0x64);
            for (int i = 0; i < n && i < 16; ++i) {
                if (at<uint8_t>(items + i * 12, 0) != 0) continue;
                uint32_t uid = at<uint32_t>(items + i * 12, 4);
                void* u = lookup(&uid);
                if (!u || ai(u)) { sv->out(sink, "unit %u skipped\n", uid); continue; }
                int type = otype(u, p, (want & 1) ? 0 : 1);
                bool ok = type != 2 && can(u, type);
                sv->out(sink, "unit %u: order type %d, can %d\n", uid, type, ok);
                if (!ok) continue;
                alignas(16) unsigned char buf[0x170] = {};
                ctor(buf, 1, uid, id, type, 2, (want & 2) ? 0 : 1);
                post(buf, 0xe, nullptr);
                if (dtor) dtor(buf);
                sv->out(sink, "posted%s\n", dtor ? "" : " (no destructor symbol: buffer left)");
            }
        }
    } else if (cmd == "regions") {
        // CAbstractGameDatabase<CGeographicalRegionDatabase>::_pInstance +0x88 regions (+0x94 count); a region's +0x10
        // key, +0x28 tag 'GDbO'; CCountyManager::GetGeographicalRegionCache(region) const (member, x0 the county
        // manager = [gs+0x88]+0x14c10, returns a pointer): +0 county indices (+0xc count), +0x18 adjacent county
        // indices (+0x24), +0x68 AABB of province centres; CGeographicalRegion::GetNameNoTooltip() const (member,
        // CString through x8). (The regions agent's static reading, 2026-11-21.)
        auto dbp = (void**)sv->sym("__ZN21CAbstractGameDatabaseI27CGeographicalRegionDatabaseE10_pInstanceE");
        auto cache = (const char* (*)(const void*, const void*))sv->sym("__ZNK14CCountyManager26GetGeographicalRegionCacheERK19CGeographicalRegion");
        auto rname = (RetStr (*)(const void*))sv->sym("__ZNK19CGeographicalRegion16GetNameNoTooltipEv");
        auto gsp = (void**)sv->sym("_g_CurrentGameState");
        char* cm = at<char*>(gsp ? at<void*>(gsp, 0) : nullptr, 0x88);
        void* db = dbp ? at<void*>(dbp, 0) : nullptr;
        if (!db || !cache || !rname || !cm) { sv->out(sink, "missing\n"); lock_dtor(lock); return; }
        cm += 0x14c10;
        void** arr = at<void**>(db, 0x88);
        int n = at<int>(db, 0x94);
        sv->out(sink, "%d regions\n", n);
        for (int i = 0; i < n; ++i) {
            void* r = at<void*>(arr, i * 8);
            std::string key = game::str(sv, (char*)r + 0x10);
            if (key.rfind("world_", 0) != 0) continue;
            const char* c = cache(cm, r);
            sv->out(sink, "%s \"%s\": %d counties, %d bordering counties, box (%d,%d)-(%d,%d)\n", key.c_str(),
                    take(rname(r)).c_str(), at<int>(c, 0xc), at<int>(c, 0x24), at<int>(c, 0x68), at<int>(c, 0x6c),
                    at<int>(c, 0x70), at<int>(c, 0x74));
        }
    } else if (cmd == "grant" || cmd == "grantpick") {
        // GUI mode 6. The window is view 0xf: [handler+0x90+0xf*8] = handler+0x108 [OnLeftMouseUp].
        // CGrantTitlesInteractionWindow::GetProvinceTooltip(CProvince const&) const: member, x1 the province, an
        // object through x8 (BuildProvinceTooltip's; the first 24 bytes read as a CString, a larger buffer given).
        // SelectTitle(CLandedTitle const&): member; the barony, else its county, in the confirmation window's list,
        // toggled when selectable, then RefreshTargetsAndScope (read whole here).
        void* win = at<void*>(h, 0x108);
        const void* p = province(id);
        if (at<uint32_t>(h, 0x58) != 6 || !win || !p) { sv->out(sink, "not in grant titles (mode %u)\n", at<uint32_t>(h, 0x58)); lock_dtor(lock); return; }
        if (cmd == "grant") {
            struct Big { RetStr s[4]; };
            auto tipf = (Big (*)(const void*, const void*))sv->sym("__ZNK29CGrantTitlesInteractionWindow18GetProvinceTooltipERK9CProvince");
            Big b = tipf(win, p);
            sv->out(sink, "%s: %s\n", pname(id).c_str(), take(b.s[0]).c_str());
        } else {
            auto selt = (void (*)(void*, const void*))sv->sym("__ZN29CGrantTitlesInteractionWindow11SelectTitleERK12CLandedTitle");
            const void* barony = want > 0 ? title_of_tier(id, want) : title(at<uint32_t>(p, 0x998));
            if (selt && barony) selt(win, barony);
            sv->out(sink, "SelectTitle(%s)\n", tname(barony).c_str());
        }
    } else {
        sv->out(sink, "commands: mode, defines, cost:ID, tip:ID,TIER, frame:ID,TIER, select:UNIT, move:PROV, order:PROV[,1 append|2 no gather]\n");
    }
    lock_dtor(lock);
}
