// Every army and fleet on the map, under the game-state lock (research; Mac arm64, game 1.21.0 only).
//   /probe?name=units              the first 40 units: kind, where, where to, owner
//   /probe?name=units&arg=all      every unit (counts only past the first 40)
// Layouts (an agent's static reading, 2026-11-19; checked live here):
//   TPdxRef<CUnit>::_pDatabase: +0x20 entries of 16 bytes (object at +8), +0x2c slots; a unit's +0x10 its id and
//     +0x14 'Unit'                                                      [TPdxRefDatabase BuildObjectList]
//   CUnit +0x18 kind (0 army, 1 fleet), +0x20 CProvince* where it is, +0x38 its path (pointers to province headers,
//     the first int the id; [count-1] the destination), +0x44 the path's length, +0x174 owner (character ref)
//   TPdxRef<CCharacter>::_pDatabase: as above; a character's +0x18 its id, +0x1c 'Char'
// Names come from the game's text engine: PdxDataLocalizeEx with a CProvince (scope PROVINCE) or a CCharacter
// (scope CHARACTER), both read whole (static; x0 view, x1 null, x2 name, x3 pointer to the object pointer; x8).
#include "game.h"
#include <cstdio>

namespace {
struct RetStr { unsigned char b[24]; };
struct View { const char* p; int n; uint8_t flag; };
using LockCtor = void (*)(void*, int, const char*);
using LockDtor = void (*)(void*);
using Localize = RetStr (*)(const View*, void*, const char*, const void**);

std::string take(const Services* sv, RetStr r) {
    std::string s = game::str(sv, r.b, 2000);
    if (r.b[23] & 0x80) { void* p; memcpy(&p, r.b, 8); ::operator delete(p); }
    return game::one_line(s);
}
template <class T> T at(const Services* sv, const void* base, size_t off) {
    T v{};
    if (base) game::rd(sv, base, off, &v);
    return v;
}
const void* by_ref(const Services* sv, const char* db_sym, uint32_t ref, size_t id_off, uint32_t tag) {
    if (ref == 0xffffffffu) return nullptr;
    auto dbp = (void**)sv->sym(db_sym);
    void* db = dbp ? at<void*>(sv, dbp, 0) : nullptr;
    if (!db || (ref & 0xffffff) >= at<uint32_t>(sv, db, 0x2c)) return nullptr;
    void* o = at<void*>(sv, at<char*>(sv, db, 0x20) + (ref & 0xffffff) * 16, 8);
    return o && at<uint32_t>(sv, o, id_off) == ref && at<uint32_t>(sv, o, id_off + 4) == tag ? o : nullptr;
}
}  // namespace

extern "C" void probe_run(const Services* sv, void* sink) {
    auto lock_ctor = (LockCtor)sv->sym("__ZN20CScopedGameStateLockC1E16EGameStateAccessPKc");
    auto lock_dtor = (LockDtor)sv->sym("__ZN20CScopedGameStateLockD1Ev");
    auto loc_prov = (Localize)sv->sym(
        "__Z17PdxDataLocalizeExIJRA9_KcRPK9CProvinceEE7CStringRK14CPdxStringViewP39CPdxDataFactoryMissingStatementCallbackDpOT_");
    auto loc_char = (Localize)sv->sym(
        "__Z17PdxDataLocalizeExIJRA10_KcRPK10CCharacterEE7CStringRK14CPdxStringViewP39CPdxDataFactoryMissingStatementCallbackDpOT_");
    auto dbp = (void**)sv->sym("__ZN7TPdxRefI5CUnitE10_pDatabaseE");
    if (!lock_ctor || !lock_dtor || !loc_prov || !loc_char || !dbp) { sv->out(sink, "missing a symbol\n"); return; }
    const bool all = !strcmp(sv->arg, "all");
    alignas(16) unsigned char lock[0x48];
    lock_ctor(lock, 1, "ck3access probe");
    auto pname = [&](const void* prov) {
        if (!prov) return std::string("?");
        static const char e[] = "[PROVINCE.GetNameNoTooltip]";
        View v{e, (int)sizeof e - 1, 0};
        return take(sv, loc_prov(&v, nullptr, "PROVINCE", &prov));
    };
    auto cname = [&](const void* ch) {
        if (!ch) return std::string("nobody");
        static const char e[] = "[CHARACTER.GetUINameNoTooltip]";
        View v{e, (int)sizeof e - 1, 0};
        return take(sv, loc_char(&v, nullptr, "CHARACTER", &ch));
    };
    void* db = at<void*>(sv, dbp, 0);
    int slots = at<int>(sv, db, 0x2c), armies = 0, fleets = 0, moving = 0, shown = 0;
    char* entries = at<char*>(sv, db, 0x20);
    auto gsp = (void**)sv->sym("_g_CurrentGameState");
    char* pm = at<char*>(sv, gsp ? at<void*>(sv, gsp, 0) : nullptr, 0x88) + 0x4118;
    void** provs = at<void**>(sv, pm, 0x28);
    for (int i = 0; i < slots; ++i) {
        void* u = at<void*>(sv, entries + i * 16, 8);
        if (!u || at<uint32_t>(sv, u, 0x14) != 0x556e6974) continue;
        int kind = at<int>(sv, u, 0x18);
        (kind == 1 ? fleets : armies)++;
        int plen = at<int>(sv, u, 0x44);
        if (plen > 0) moving++;
        if (shown >= 40 && !all) continue;
        if (all && shown >= 40) continue;
        ++shown;
        const void* where = at<void*>(sv, u, 0x20);
        std::string to;
        if (plen > 0) {
            void* hdr = at<void*>(sv, at<void**>(sv, u, 0x38), (plen - 1) * 8);
            int dest = at<int>(sv, hdr, 0);
            to = ", moving " + std::to_string(plen) + " steps to " + pname(at<void*>(sv, provs, dest * 8));
        }
        const void* owner = by_ref(sv, "__ZN7TPdxRefI10CCharacterE10_pDatabaseE", at<uint32_t>(sv, u, 0x174), 0x18, 0x43686172);
        sv->out(sink, "%s in %s%s; owner %s\n", kind == 1 ? "fleet" : "army", pname(where).c_str(), to.c_str(), cname(owner).c_str());
    }
    lock_dtor(lock);
    sv->out(sink, "%d armies, %d fleets, %d moving (%d slots)\n", armies, fleets, moving, slots);
}
