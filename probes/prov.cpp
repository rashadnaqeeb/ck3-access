// A province described by the game itself, under the game-state lock (research; Mac arm64, game 1.21.0 only).
//   /probe?name=prov&arg=45                       the hover tooltip and a set of text-engine expressions for 45
//   /probe?name=prov&arg=45|[PROVINCE.GetName]    one expression of the game's text engine, PROVINCE = 45
//   /probe?name=prov&arg=45|select                CIngameInterfaceHandler::SelectProvince(45): the game's own click
// Everything runs inside CScopedGameStateLock(access 1 = read, "ck3access probe") on the main thread, and the
// time taken to acquire it is printed. Read whole before use (2026-11-19):
//   CScopedGameStateLock C1(EGameStateAccess, char const*): tail-calls the three-argument form with the sync
//     status "access == 2"; the object is 0x48 bytes; D1 undoes it (game-facts, threads).
//   NProvinceInterface::GetProvinceTooltip(CProvince const&, bool, bool, bool): static, x0 w1 w2 w3, returns two
//     CStrings (48 bytes) through x8: the text and the click hint. The hover tooltip calls it (false, mode==1,
//     mode!=1).
//   PdxDataLocalizeEx<char const(&)[9], CProvince const*&>(CPdxStringView const&, callback, name, CProvince const*&):
//     static, x0 the view {char*, int length, byte 0}, x1 null, x2 the scope's name (8 letters), x3 a pointer to the
//     province pointer; returns a CString through x8 (builds a CPdxAnyDataContainer, calls PdxDataParseAndLocalize).
//   CIngameInterfaceHandler::SelectProvince(int): member; selects and opens the map mode's view (agent's reading;
//     not yet read here line by line: the probe runs it only on request).
//   handler+0x6d8 the current CMapMode*, its +0x10 key (std::string)   [agent: SetMapMode, CMapMode::ReadMember]
#include "game.h"
#include <chrono>
#include <cstdio>
#include <vector>

namespace {
struct RetStr { unsigned char b[24]; };
struct RetPair { RetStr text, hint; };
struct View { const char* p; int n; uint8_t flag; };
using LockCtor = void (*)(void* self, int access, const char* label);
using LockDtor = void (*)(void* self);
using Tooltip = RetPair (*)(const void* province, bool, bool, bool);
using Localize = RetStr (*)(const View*, void* callback, const char* name, const void** province);
using Select = void (*)(void* handler, int id);

std::string take(const Services* sv, RetStr r) {
    std::string s = game::str(sv, r.b, 4000);
    if (r.b[23] & 0x80) { void* p; memcpy(&p, r.b, 8); ::operator delete(p); }
    return s;
}
template <class T> T at(const Services* sv, const void* base, size_t off) {
    T v{};
    if (base) game::rd(sv, base, off, &v);
    return v;
}
}  // namespace

extern "C" void probe_run(const Services* sv, void* sink) {
    auto lock_ctor = (LockCtor)sv->sym("__ZN20CScopedGameStateLockC1E16EGameStateAccessPKc");
    auto lock_dtor = (LockDtor)sv->sym("__ZN20CScopedGameStateLockD1Ev");
    auto tooltip = (Tooltip)sv->sym("__ZN18NProvinceInterface18GetProvinceTooltipERK9CProvincebbb");
    auto localize = (Localize)sv->sym(
        "__Z17PdxDataLocalizeExIJRA9_KcRPK9CProvinceEE7CStringRK14CPdxStringViewP39CPdxDataFactoryMissingStatementCallbackDpOT_");
    auto access = (void* (*)())sv->sym("__Z35AccessCurrentIngameInterfaceHandlerv");
    auto select = (Select)sv->sym("__ZN23CIngameInterfaceHandler14SelectProvinceEi");
    if (!lock_ctor || !lock_dtor || !tooltip || !localize || !access || !select) {
        sv->out(sink, "missing a symbol: lock %p %p tooltip %p localize %p access %p select %p\n", (void*)lock_ctor,
                (void*)lock_dtor, (void*)tooltip, (void*)localize, (void*)access, (void*)select);
        return;
    }
    std::string arg = sv->arg;
    std::string expr;
    size_t bar = arg.find('|');
    if (bar != std::string::npos) { expr = arg.substr(bar + 1); arg = arg.substr(0, bar); }
    int id = atoi(arg.c_str());
    void* h = access();
    if (!h) { sv->out(sink, "not in a game\n"); return; }

    alignas(16) unsigned char lock[0x48];
    auto t0 = std::chrono::steady_clock::now();
    lock_ctor(lock, 1, "ck3access probe");
    auto t1 = std::chrono::steady_clock::now();
    sv->out(sink, "lock taken in %lld us\n", (long long)std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());

    auto gsp = (void**)sv->sym("_g_CurrentGameState");
    char* pm = at<char*>(sv, gsp ? at<void*>(sv, gsp, 0) : nullptr, 0x88);
    const void* prov = nullptr;
    if (pm) {
        pm += 0x4118;
        if (id >= 1 && id < at<int>(sv, pm, 0x34)) prov = at<void*>(sv, at<void**>(sv, pm, 0x28), id * 8);
    }
    if (!prov || at<uint32_t>(sv, prov, 0xafc) != 0x50726f76) {
        sv->out(sink, "no live province %d\n", id);
    } else if (expr == "select") {
        select(h, id);
        sv->out(sink, "SelectProvince(%d) called\n", id);
    } else {
        void* mode = at<void*>(sv, h, 0x6d8);
        sv->out(sink, "map mode: %s\n", mode ? game::str(sv, (const char*)mode + 0x10).c_str() : "?");
        std::vector<std::string> exprs;
        if (!expr.empty()) exprs.push_back(expr);
        else exprs = {"[PROVINCE.GetNameNoTooltip]", "[PROVINCE.GetTerrain.GetNameNoTooltip]",
                      "[PROVINCE.GetCounty.GetTitle.GetNameNoTooltip]", "[PROVINCE.GetCounty.GetHolder.GetUINameNoTooltip]",
                      "[PROVINCE.GetTitle.GetDeJureLiegeOfTier('(int32)4').GetNameNoTooltip]"};
        for (const std::string& e : exprs) {
            View v{e.c_str(), (int)e.size(), 0};
            sv->out(sink, "%s => %s\n", e.c_str(), game::one_line(take(sv, localize(&v, nullptr, "PROVINCE", &prov))).c_str());
        }
        if (expr.empty()) {
            RetPair r = tooltip(prov, false, false, true);
            sv->out(sink, "tooltip: %s\n", game::one_line(take(sv, r.text)).c_str());
            sv->out(sink, "click hint: %s\n", game::one_line(take(sv, r.hint)).c_str());
        }
    }
    lock_dtor(lock);
    sv->out(sink, "lock released\n");
}
