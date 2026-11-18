// The Game Rules window's own data, read without its widgets. The window's list is a `fixedgridbox`, which builds
// widgets only for the rules in view (8 of 86 at the main menu): the rest exist only here.
// Research for src/game/rules.cpp.
//   /probe?name=rules              every rule the window would show: name, chosen setting (n of m), description
//   /probe?name=rules&arg=all      the same for the unfiltered list
//   /probe?name=rules&arg=next:N   CALLS CGuiGameRule::Next() on visible rule N (nothing is applied until Apply)
//   /probe?name=rules&arg=prev:N   the same with Prev()
#include "game.h"

using namespace game;

// CPdxArray<T, int>: data pointer, then the count 12 bytes in.
struct Array { void* data = nullptr; int count = 0; };
static Array array_at(const Services* sv, const void* a) {
    Array out;
    if (!a || !rd(sv, a, 0, &out.data) || !rd(sv, a, 12, &out.count) || out.count < 0 || out.count > 100000) return {};
    return out;
}

extern "C" void probe_run(const Services* sv, void* sink) {
    auto app = (void* (*)())sv->sym("__ZN21CInterfaceApplication26AccessInterfaceInstancePtrEv");
    auto rules_of = (void* (*)(void*))sv->sym("__ZN21CInterfaceApplication15AccessGameRulesEv");
    auto visible = (void* (*)(void*))sv->sym("__ZN19CJominiGameRulesGui21AccessVisibleSettingsEv");
    auto every = (void* (*)(void*))sv->sym("__ZN19CJominiGameRulesGui14AccessSettingsEv");
    auto shown = (bool (*)(const void*))sv->sym("__ZNK19CJominiGameRulesGui7IsShownEv");
    auto rule_name = (std::string (*)(const void*))sv->sym("__ZNK9CGameRule7GetNameEv");
    auto setting_name = (std::string (*)(const void*))sv->sym("__ZNK16CGameRuleSetting7GetNameEv");
    auto setting_desc = (std::string (*)(const void*))sv->sym("__ZNK16CGameRuleSetting14GetDescriptionEv");
    auto next = (void (*)(void*))sv->sym("__ZN19CJominiGameRulesGui12CGuiGameRule4NextEv");
    auto prev = (void (*)(void*))sv->sym("__ZN19CJominiGameRulesGui12CGuiGameRule4PrevEv");
    if (!app || !rules_of || !visible || !every || !shown || !rule_name || !setting_name || !setting_desc || !next || !prev) {
        sv->out(sink, "a symbol is missing\n");
        return;
    }
    void* a = app();
    void* gui = a ? rules_of(a) : nullptr;
    sv->out(sink, "interface application %p, game rules gui %p (%s)\n", a, gui, gui ? class_of(sv, gui).c_str() : "none");
    if (!gui) return;
    sv->out(sink, "shown %d\n", shown(gui));
    // CStaticLexer::FindTok returns 12 for a word the lexer does not know (read whole, 2026-11-18)
    struct View { const char* p; int n; unsigned char flag; } known{"blocks_achievements", 19, 0}, unknown{"no_such_flag_xyz", 16, 0};
    auto find_token = (int (*)(const View*))sv->sym("__ZN12CStaticLexer7FindTokERK14CPdxStringView");
    if (find_token) sv->out(sink, "token blocks_achievements %d, an unknown word %d\n", find_token(&known), find_token(&unknown));

    const std::string arg = sv->arg;
    const bool all = arg == "all";
    const Array list = array_at(sv, all ? every(gui) : visible(gui));
    sv->out(sink, "%s: %d rules\n", all ? "all" : "visible", list.count);

    const size_t colon = arg.find(':');
    const std::string cmd = arg.substr(0, colon);
    const int target = colon == std::string::npos ? -1 : atoi(arg.c_str() + colon + 1);

    for (int i = 0; i < list.count; i++) {
        // the unfiltered list holds the pairs themselves (16 bytes each), the visible one pointers to them
        void* pair = nullptr;
        if (all) pair = (char*)list.data + i * 16;
        else if (!sv->read((void**)list.data + i, &pair, sizeof pair)) continue;
        void* rule = nullptr;
        void* setting = nullptr;
        if (!pair || !rd(sv, pair, 0, &rule) || !rd(sv, pair, 8, &setting) || !rule || !setting) continue;
        if (i == target && (cmd == "next" || cmd == "prev")) {
            (cmd == "next" ? next : prev)(pair);
            rd(sv, pair, 8, &setting);
        }
        const Array options = array_at(sv, (char*)rule + 0x30);   // CGameRule's settings   [CGuiGameRule::Next]
        int chosen = -1;
        for (int k = 0; k < options.count; k++) {
            void* o = nullptr;
            if (sv->read((void**)options.data + k, &o, sizeof o) && o == setting) chosen = k;
        }
        sv->out(sink, "%d. [%s] %s = %s (%d of %d)\n      %s\n", i, str(sv, (char*)rule + 0x10).c_str(),
                one_line(rule_name(rule)).c_str(), one_line(setting_name(setting)).c_str(), chosen + 1, options.count,
                one_line(setting_desc(setting)).substr(0, 160).c_str());
    }
}
