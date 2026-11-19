// The map camera and the province image (research; Mac arm64, game 1.21.0 only).
//   /probe?name=cam                 the camera's state: focus point, zoom, zoom step and the steps
//   /probe?name=cam&arg=zoom:N      CJominiCamera::ZoomToStep(N) (N a step index, or min / max)
//   /probe?name=cam&arg=at:X,Y      the province id in the game's in-memory province image at column X, memory row Y
//   /probe?name=cam&arg=pan:ID      CIngameInterfaceHandler::PanCameraToProvince(province ID, false). Game PAUSED.
// Read whole before use (2026-11-19):
//   AccessCurrentIngameInterfaceHandler(): static, no arguments; the handler or null outside a game.
//   handler+0x6c8 CJominiCamera*                                 [PanCameraToProvince]
//   CJominiCamera::ZoomToStep(int): member, w1 the step; ignores a step out of range; writes the target zoom
//     (+0x734), the step (+0x744), then UpdateInternalCamera (camera fields and matrices only). Steps: +0x7b0 float*,
//     +0x7bc count. Focus point +0x710 (x, y, z), zoom +0x71c, target point +0x728, target zoom +0x734.
//   PanCameraToProvince(CProvince const&, bool zoom): member; reads the province's template, sets the camera
//     target (SetCameraTargetPosition) and with zoom set may ZoomToStep.
//   CJominiMap::_pJominiMap +0x1f8 CMapGenerator*: +0x20 uint16_t* ids, +0x50 width, +0x54 height  [agent's
//     reading of the CJominiMap constructor, CFillProvinceIDs, ReconstructProvinceImage; checked live here]
//   handler+0x704 the province under the mouse                    [CIngameInterfaceHandler::Update]
#include "game.h"
#include <cstdio>

namespace {
template <class T> T at(const Services* sv, const void* base, size_t off) {
    T v{};
    if (base) game::rd(sv, base, off, &v);
    return v;
}
}  // namespace

extern "C" void probe_run(const Services* sv, void* sink) {
    auto access = (void* (*)())sv->sym("__Z35AccessCurrentIngameInterfaceHandlerv");
    auto zoom_to = (void (*)(void*, int))sv->sym("__ZN13CJominiCamera10ZoomToStepEi");
    auto pan = (void (*)(void*, const void*, bool))sv->sym(
        "__ZN23CIngameInterfaceHandler19PanCameraToProvinceERK9CProvinceb");
    if (!access || !zoom_to || !pan) { sv->out(sink, "missing a symbol\n"); return; }
    void* h = access();
    if (!h) { sv->out(sink, "no in-game interface handler (not in a game)\n"); return; }
    void* cam = at<void*>(sv, h, 0x6c8);
    if (!cam) { sv->out(sink, "no camera\n"); return; }
    const std::string arg = sv->arg;

    if (arg.rfind("zoom:", 0) == 0) {
        int n = at<int>(sv, cam, 0x7bc);
        std::string v = arg.substr(5);
        int step = v == "min" ? 0 : v == "max" ? n - 1 : atoi(v.c_str());
        zoom_to(cam, step);
        sv->out(sink, "ZoomToStep(%d) of %d steps\n", step, n);
    } else if (arg.rfind("at:", 0) == 0) {
        auto mapp = (void**)sv->sym("__ZN10CJominiMap11_pJominiMapE");
        void* map = mapp ? at<void*>(sv, mapp, 0) : nullptr;
        void* gen = at<void*>(sv, map, 0x1f8);
        uint16_t* ids = at<uint16_t*>(sv, gen, 0x20);
        int w = at<int>(sv, gen, 0x50), hgt = at<int>(sv, gen, 0x54);
        int x = 0, y = 0;
        sscanf(arg.c_str() + 3, "%d,%d", &x, &y);
        uint16_t id = 0;
        bool ok = ids && x >= 0 && y >= 0 && x < w && y < hgt && sv->read(ids + (size_t)y * w + x, &id, 2);
        sv->out(sink, "image %dx%d; at column %d, memory row %d: %s %d\n", w, hgt, x, y, ok ? "province" : "unreadable", id);
        return;
    } else if (arg.rfind("pan:", 0) == 0) {
        auto gsp = (void**)sv->sym("_g_CurrentGameState");
        char* pm = at<char*>(sv, gsp ? at<void*>(sv, gsp, 0) : nullptr, 0x88);
        int id = atoi(arg.c_str() + 4);
        if (!pm) { sv->out(sink, "no province manager\n"); return; }
        pm += 0x4118;
        if (id < 1 || id >= at<int>(sv, pm, 0x34)) { sv->out(sink, "no such province\n"); return; }
        void* prov = at<void*>(sv, at<void**>(sv, pm, 0x28), id * 8);
        if (at<uint32_t>(sv, prov, 0xafc) != 0x50726f76) { sv->out(sink, "not a live province\n"); return; }
        pan(h, prov, false);
        sv->out(sink, "PanCameraToProvince(%d)\n", id);
    }
    float f[3], tgt[3];
    for (int i = 0; i < 3; ++i) { f[i] = at<float>(sv, cam, 0x710 + 4 * i); tgt[i] = at<float>(sv, cam, 0x728 + 4 * i); }
    int n = at<int>(sv, cam, 0x7bc);
    float* steps = at<float*>(sv, cam, 0x7b0);
    sv->out(sink, "camera: focus (%.0f, %.0f, %.0f) zoom %.1f; target (%.0f, %.0f, %.0f) zoom %.1f; step %d of %d; mouse over %d\n",
            f[0], f[1], f[2], at<float>(sv, cam, 0x71c), tgt[0], tgt[1], tgt[2], at<float>(sv, cam, 0x734),
            at<int>(sv, cam, 0x744), n, at<int>(sv, h, 0x704));
    sv->out(sink, "steps:");
    for (int i = 0; i < n && i < 40; ++i) sv->out(sink, " %.0f", at<float>(sv, steps, 4 * i));
    sv->out(sink, "\n");
}
