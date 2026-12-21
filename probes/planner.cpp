// The activity planner's state (research; Mac arm64 only): the handler's GUI mode (+0x58), the planner (view 0x65,
// handler +0x90 + 0x65*8), its stage (+0x1980), +0x1984, its edit mode (+0x198c), the phase being edited (+0x1990)
// with its province (+8), and the offered ids (+0x1948, count +0x1954). Reads only.
#include "game.h"
using namespace game;

extern "C" void probe_run(const Services* sv, void* sink) {
    auto get = (void* (*)())sv->sym("__Z40GetCurrentIngameInterfaceHandlerIfIngamev");
    void* h = get ? get() : nullptr;
    if (!h) { sv->out(sink, "no handler\n"); return; }
    int mode = -1;
    rd(sv, h, 0x58, &mode);
    void* planner = nullptr;
    rd(sv, h, 0x90 + 0x65 * 8, &planner);
    sv->out(sink, "gui mode %d, planner %p %s\n", mode, planner, planner ? class_of(sv, planner).c_str() : "");
    if (!planner) return;
    int stage = -1, b = -1, edit = -1, count = -1;
    void* phase = nullptr;
    int* ids = nullptr;
    rd(sv, planner, 0x1980, &stage);
    rd(sv, planner, 0x1984, &b);
    rd(sv, planner, 0x198c, &edit);
    rd(sv, planner, 0x1990, &phase);
    rd(sv, planner, 0x1948, &ids);
    rd(sv, planner, 0x1954, &count);
    int province = -1;
    if (phase) rd(sv, phase, 8, &province);
    sv->out(sink, "stage %d, +0x1984 %d, edit mode %d, phase %p (province %d), offered %d:", stage, b, edit, phase, province, count);
    for (int i = 0; ids && i < count && i < 50; ++i) {
        int id = 0;
        rd(sv, ids, i * 4, &id);
        sv->out(sink, " %d", id);
    }
    sv->out(sink, "\n");
}
