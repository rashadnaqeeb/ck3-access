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
    if (arg == "playing") {
        // every event description with live instances: System::getBankList, Bank::getEventList,
        // EventDescription::getInstanceCount / getInstanceList / getPath, EventInstance::getPlaybackState /
        // getVolume (FMOD's public API; read only)
        auto banks = (int (*)(const void*, void**, int, int*))dlsym(RTLD_DEFAULT, "_ZNK4FMOD6Studio6System11getBankListEPPNS0_4BankEiPi");
        auto evlist = (int (*)(const void*, void**, int, int*))dlsym(RTLD_DEFAULT, "_ZNK4FMOD6Studio4Bank12getEventListEPPNS0_16EventDescriptionEiPi");
        auto icount = (int (*)(const void*, int*))dlsym(RTLD_DEFAULT, "_ZNK4FMOD6Studio16EventDescription16getInstanceCountEPi");
        auto ilist = (int (*)(const void*, void**, int, int*))dlsym(RTLD_DEFAULT, "_ZNK4FMOD6Studio16EventDescription15getInstanceListEPPNS0_13EventInstanceEiPi");
        auto path = (int (*)(const void*, char*, int, int*))dlsym(RTLD_DEFAULT, "_ZNK4FMOD6Studio16EventDescription7getPathEPciPi");
        auto state = (int (*)(const void*, int*))dlsym(RTLD_DEFAULT, "_ZNK4FMOD6Studio13EventInstance16getPlaybackStateEP26FMOD_STUDIO_PLAYBACK_STATE");
        auto volume = (int (*)(const void*, float*, float*))dlsym(RTLD_DEFAULT, "_ZNK4FMOD6Studio13EventInstance9getVolumeEPfS2_");
        if (!banks || !evlist || !icount || !ilist || !path || !state || !volume) { sv->out(sink, "missing FMOD call\n"); return; }
        static void* bank[256];
        static void* ev[4096];
        static void* inst[256];
        int nb = 0;
        banks(sys, bank, 256, &nb);
        for (int b = 0; b < nb; ++b) {
            int ne = 0;
            if (evlist(bank[b], ev, 4096, &ne)) continue;
            for (int e = 0; e < ne; ++e) {
                int n = 0;
                if (icount(ev[e], &n) || n == 0) continue;
                char p[512] = {};
                int got = 0;
                path(ev[e], p, sizeof p, &got);
                int ni = 0, playing = 0;
                ilist(ev[e], inst, 256, &ni);
                float loudest = 0;
                for (int i = 0; i < ni; ++i) {
                    int st = -1;
                    float v = 0, fv = 0;
                    state(inst[i], &st);
                    volume(inst[i], &v, &fv);
                    if (st == 0) ++playing;   // FMOD_STUDIO_PLAYBACK_PLAYING
                    if (fv > loudest) loudest = fv;
                }
                sv->out(sink, "%d instance(s), %d playing, volume %.2f: %s\n", n, playing, loudest, p);
            }
        }
        return;
    }
    if (arg == "bed") {
        // the nature bed's parameters (EventDescription::getParameterDescriptionCount/ByIndex: the name is the
        // description's first field) and how audible its instance is: EventInstance::getChannelGroup, then the
        // core's ChannelControl::getAudibility on the group and its sub-groups (ChannelGroup::getNumGroups,
        // getGroup, getName). FMOD's public API; read only.
        auto pcount = (int (*)(const void*, int*))dlsym(RTLD_DEFAULT, "_ZNK4FMOD6Studio16EventDescription28getParameterDescriptionCountEPi");
        auto pidx = (int (*)(const void*, int, void*))dlsym(RTLD_DEFAULT, "_ZNK4FMOD6Studio16EventDescription30getParameterDescriptionByIndexEiP33FMOD_STUDIO_PARAMETER_DESCRIPTION");
        auto ilist = (int (*)(const void*, void**, int, int*))dlsym(RTLD_DEFAULT, "_ZNK4FMOD6Studio16EventDescription15getInstanceListEPPNS0_13EventInstanceEiPi");
        auto group = (int (*)(const void*, void**))dlsym(RTLD_DEFAULT, "_ZNK4FMOD6Studio13EventInstance15getChannelGroupEPPNS_12ChannelGroupE");
        auto aud = (int (*)(void*, float*))dlsym(RTLD_DEFAULT, "_ZN4FMOD14ChannelControl13getAudibilityEPf");
        auto ngroups = (int (*)(void*, int*))dlsym(RTLD_DEFAULT, "_ZN4FMOD12ChannelGroup12getNumGroupsEPi");
        auto sub = (int (*)(void*, int, void**))dlsym(RTLD_DEFAULT, "_ZN4FMOD12ChannelGroup8getGroupEiPPS0_");
        auto gname = (int (*)(void*, char*, int))dlsym(RTLD_DEFAULT, "_ZN4FMOD12ChannelGroup7getNameEPci");
        void* d = nullptr;
        if (!pcount || !pidx || !ilist || !group || !aud || !ngroups || !sub || !gname ||
            get_event(sys, "event:/SFX/Ambience/2D/Nature/masterAmbienceSystem", &d) || !d) {
            sv->out(sink, "missing\n");
            return;
        }
        int n = 0;
        pcount(d, &n);
        sv->out(sink, "parameters:");
        for (int i = 0; i < n; ++i) {
            alignas(8) unsigned char desc[128] = {};
            if (!pidx(d, i, desc)) { const char* nm; memcpy(&nm, desc, 8); sv->out(sink, " %s", nm ? nm : "?"); }
        }
        sv->out(sink, "\n");
        void* inst[4];
        int ni = 0;
        ilist(d, inst, 4, &ni);
        for (int i = 0; i < ni; ++i) {
            void* g = nullptr;
            if (group(inst[i], &g) || !g) { sv->out(sink, "instance %d: no channel group\n", i); continue; }
            struct Walk {
                decltype(aud) a; decltype(ngroups) ng; decltype(sub) s; decltype(gname) nm; const Services* sv; void* sink;
                void go(void* g, int depth) {
                    float v = -1; char name[128] = {};
                    a(g, &v); nm(g, name, sizeof name);
                    sv->out(sink, "%*s%s audibility %.3f\n", depth * 2, "", name, v);
                    int k = 0; ng(g, &k);
                    for (int j = 0; j < k && depth < 4; ++j) { void* c = nullptr; if (!s(g, j, &c) && c) go(c, depth + 1); }
                }
            } w{aud, ngroups, sub, gname, sv, sink};
            w.go(g, 0);
        }
        return;
    }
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
