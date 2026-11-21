// The map's sound, read live (research; Mac arm64, game 1.21.0 only). Works muted: FMOD still runs its logic.
//   /probe?name=mapaudio&arg=params   the global parameters the map sets (the nine terrain beds, MapHeight,
//                                     CameraHeight) as FMOD has them now, and the camera's step
//   /probe?name=mapaudio&arg=dist     each map emitter event's minimum and maximum distance
// Read whole before use (2026-11-21): NPdxAudio2::CPdxAudio2::AccessInstance (static, the context or null; the
// binding's reading). The context's +0x80 is the FMOD::Studio::System* (SContext::GetEventInfo,
// SContext::GetParameterID and SContext::GetParameter each load [x0+0x80] and pass it as `this` to the FMOD Studio
// call). The FMOD Studio calls are FMOD's public API, found with dlsym in the game's libfmodstudio:
// System::getParameterByName(name, float* value, float* final), System::getEvent(path, EventDescription**),
// EventDescription::getMinMaxDistance(float*, float*); each returns FMOD_RESULT (0 = OK). They read only.
#include "game.h"
#include <cstdio>
#include <dlfcn.h>

namespace {
template <class T> T at(const Services* sv, const void* base, size_t off) {
    T v{};
    if (base) game::rd(sv, base, off, &v);
    return v;
}
}  // namespace

extern "C" void probe_run(const Services* sv, void* sink) {
    auto instance = (void* (*)())sv->sym("__ZN10NPdxAudio210CPdxAudio214AccessInstanceEv");
    auto get_param = (int (*)(const void*, const char*, float*, float*))dlsym(
        RTLD_DEFAULT, "_ZNK4FMOD6Studio6System18getParameterByNameEPKcPfS4_");
    auto get_event = (int (*)(const void*, const char*, void**))dlsym(
        RTLD_DEFAULT, "_ZNK4FMOD6Studio6System8getEventEPKcPPNS0_16EventDescriptionE");
    auto minmax = (int (*)(const void*, float*, float*))dlsym(
        RTLD_DEFAULT, "_ZNK4FMOD6Studio16EventDescription17getMinMaxDistanceEPfS2_");
    void* ctx = instance ? instance() : nullptr;
    void* sys = at<void*>(sv, ctx, 0x80);
    if (!sys || !get_param || !get_event || !minmax) {
        sv->out(sink, "missing: context %p system %p param %p event %p minmax %p\n", ctx, sys, (void*)get_param,
                (void*)get_event, (void*)minmax);
        return;
    }
    const std::string arg = sv->arg;
    if (arg == "dist") {
        static const char* events[] = {
            "event:/SFX/Ambience/3DMapEmitters/Holdings/Castle/western_castle",
            "event:/SFX/Ambience/3DMapEmitters/Holdings/Castle/nordic_castle",
            "event:/SFX/Ambience/3DMapEmitters/Holdings/Castle/mena_castle",
            "event:/SFX/Ambience/3DMapEmitters/Holdings/City/western_city",
            "event:/SFX/Ambience/3DMapEmitters/Holdings/City/tribal_city",
            "event:/SFX/Ambience/3DMapEmitters/Holdings/City/sea_city",
            "event:/SFX/Ambience/3DMapEmitters/Holdings/Temples/church_temple",
            "event:/SFX/Ambience/3DMapEmitters/Holdings/Temples/mosque_temple",
            "event:/SFX/Ambience/3DMapEmitters/Holdings/Temples/pagan_temple",
            "event:/SFX/Ambience/3DMapEmitters/Holdings/Siege/sfx_amb_3d_holdings_siege_amb",
            "event:/SFX/Animations/Units/combat_ambience",
            "event:/SFX/VFX/vfx_winter_heavy",
            "event:/SFX/Ambience/2D/Nature/masterAmbienceSystem",
        };
        for (const char* e : events) {
            void* d = nullptr;
            float mn = -1, mx = -1;
            int r = get_event(sys, e, &d);
            int r2 = d ? minmax(d, &mn, &mx) : -1;
            sv->out(sink, "%s: %s min %.0f max %.0f\n", e + 7, r == 0 && r2 == 0 ? "ok" : "FAILED", mn, mx);
        }
        return;
    }
    static const char* names[] = {"Desert", "Field", "Forest", "Hills", "Mountain", "Ocean", "River", "Steppe",
                                  "Taiga", "MapHeight", "CameraHeight"};
    auto access = (void* (*)())sv->sym("__Z35AccessCurrentIngameInterfaceHandlerv");
    void* h = access ? access() : nullptr;
    void* cam = at<void*>(sv, h, 0x6c8);
    sv->out(sink, "step %d focus (%.0f, %.0f):", at<int>(sv, cam, 0x744), at<float>(sv, cam, 0x710), at<float>(sv, cam, 0x718));
    for (const char* n : names) {
        float v = -1, f = -1;
        int r = get_param(sys, n, &v, &f);
        if (r) sv->out(sink, " %s ?", n);
        else sv->out(sink, " %s %.2f", n, f);
    }
    sv->out(sink, "\n");
}
