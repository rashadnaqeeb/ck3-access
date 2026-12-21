// The mod's core library: everything the mod does, loaded into the game by the loader (host.h) and replaceable while
// the game runs. This file is its four entry points and the per-frame order of work.
//
// Entry points only: the work is in app/app.cpp.
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <string>

#include <optional>

#include "app/app.h"
#include "app/speech.h"
#include "core/controls.h"
#include "core/loc.h"
#include "game/rowcheck.h"
#include "game/audio.h"
#include "game/binding.h"
#include "game/build.h"
#include "game/character_list.h"
#include "game/text.h"
#include "game/gui.h"
#include "game/hud.h"
#include "game/frontend.h"
#include "game/views.h"
#include "game/rules.h"
#include "game/scan.h"
#include "host.h"
#include "platform.h"

using namespace ck3;

namespace {

const Services* g_sv = nullptr;
unsigned long g_ticks = 0;
game::build::Info g_build;
bool g_off = false;   // this build of the game is not one the mod was verified on: the mod touches nothing
bool g_gave_up = false;   // or the loader gave up on the core after repeated failures: one spoken line, then nothing
// How long the mod's part of a frame takes: the last 120 ticks, for `core status`. The game waits for it.
double g_tick_ms[120] = {};
// When each of the last 120 ticks came and what the game's own frame counter said then: how often the mod is
// called, against how often the game draws (on Windows the mod is called from the game's message pump).
std::chrono::steady_clock::time_point g_tick_at[120];
int g_tick_frame[120];
int g_fail_next_tick = 0;   // dev: 1 = throw, 2 = fault, 3 = fault inside the game-state lock with the current data
                            // contexts on this tick's stack (as a fault in the engine leaves them), in the next tick
// The game's own C function: its current language as a C string, or null before its localization exists. A pure
// read of CLocalizationManager::_pInstance (read from its code 2026-11-18, docs/re_mac_binary.md).
const char* (*g_current_language)() = nullptr;
std::string g_game_language;  // as the game spelled it, for the status line

// The mod's language follows the game's, polled: a switch in the game's settings applies to the next line spoken.
void follow_game_language() {
  if (!g_current_language) return;
  const char* name = g_current_language();
  if (!name || !*name || g_game_language == name) return;
  g_game_language = name;
  std::string_view language = g_game_language;
  if (language.substr(0, 2) == "l_") language.remove_prefix(2);
  loc::current().set_language(language);
  g_sv->log("core: game language \"%s\", speaking %s", name, loc::current().language().c_str());
}

}  // namespace

extern "C" CK3A_EXPORT int ck3a_start(const Services* sv) {
  if (!sv || sv->abi != kServicesAbi) return 1;
  g_sv = sv;
  g_ticks = 0;
  // FIRST: which build of the game this is. Steam patches the game unasked, and every layout in src/game belongs
  // to one exact program file (game/build.h). This line is the top of every run's log.
  g_build = game::build::read();
  const char* verified = game::build::verified(g_build);
  if (platform::has_env("CK3ACCESS_TEST_UNKNOWN_BUILD")) verified = nullptr;   // dev: to see what an unknown build does
  const bool forced = platform::has_env("CK3ACCESS_ANY_BUILD");
  sv->log("core: GAME BUILD: %s", game::build::describe(g_build).c_str());
  if (verified) sv->log("core: a verified build: %s", verified);
  else sv->log("core: NOT A VERIFIED BUILD (a game patch?). The mod is OFF: its layouts were read from other builds.%s",
               forced ? " CK3ACCESS_ANY_BUILD is set: running anyway, for research; expect nonsense or a crash." : "");
  g_off = !verified && !forced;
  // The loader's two words to a core it loads after a failure (src/mac/loader.cpp, "a core that fails"): this is a
  // core RESTARTED after the one before it failed in its tick, or the loader has GIVEN UP after several failures
  // and loads this one only to say so.
  const bool restarted = platform::has_env("CK3ACCESS_RESTARTED");
  g_gave_up = platform::has_env("CK3ACCESS_GAVE_UP");
  platform::set_env("CK3ACCESS_RESTARTED", nullptr);
  if (g_gave_up) g_off = true;
  loc::current().log = [](std::string_view m) { g_sv->log("loc: %.*s", static_cast<int>(m.size()), m.data()); };
  loc::current().set_root(std::string(sv->dir) + "/locale");
  core::controls::install_announcer_wording();
  // The game binding: where this build of the game keeps everything the mod uses (game/binding.h). Binding only
  // looks names up; nothing of the game is read or called through it on a build that is not verified, except the
  // game's own C function for its language, which is asked by name and has no layout to be wrong about.
  game::binding::bind(sv);
  g_current_language = game::binding::table().current_language;
  if (!g_current_language) sv->log("core: LocalizeGetCurrentLanguage not found; speaking English");
  follow_game_language();
  if (g_off) {
    // One spoken line, and nothing else: no reading of the game's memory, no keys taken.
    speech::set_muted(platform::has_env("CK3ACCESS_MUTE") && !platform::has_env("CK3ACCESS_VOICE"));
    speech::start(sv->dir, [](const std::string& m) { g_sv->log("%s", m.c_str()); });
    speech::speak(g_gave_up ? loc::text("mod.stopped") : loc::text("mod.unsupported_build", {{"version", g_build.version}}), false);
    return 0;
  }
  if (!game::binding::table().gui_unavailable.empty())
    sv->log("core: NOT AVAILABLE on this platform yet: %s", game::binding::table().gui_unavailable.c_str());
  std::string gui_error;
  if (!game::init(sv, &gui_error)) sv->log("core: the GUI layer is off: %s", gui_error.c_str());
  else if (!game::rules::init(sv, &gui_error)) sv->log("core: the game rules are off: %s", gui_error.c_str());
  game::frontend::init(sv);
  game::views::init(sv);
  // A dev run (tools/mac/run.sh sets CK3ACCESS_MUTE) is silent unless the voice was turned on: the game is being
  // driven in the background and must not talk over whoever is at the Mac. The choice is kept in the process's
  // environment so that it survives a reload of this library.
  speech::set_muted(platform::has_env("CK3ACCESS_MUTE") && !platform::has_env("CK3ACCESS_VOICE"));
  speech::start(sv->dir, [](const std::string& m) { g_sv->log("%s", m.c_str()); });
  speech::speak(loc::text(restarted ? "mod.restarted" : "mod.loaded"), false);
  app::start(sv);
  return 0;
}

extern "C" CK3A_EXPORT void ck3a_tick(void) {
  g_ticks++;
  if (g_off) return;
  if (g_fail_next_tick == 1) { g_fail_next_tick = 0; throw std::runtime_error("failing on request"); }
  if (g_fail_next_tick == 2) { g_fail_next_tick = 0; *reinterpret_cast<volatile int*>(8) = 1; }
  static bool told_contexts = false;
  if (game::text::begun() && !told_contexts) {
    told_contexts = true;
    g_sv->log("core: the game's current data contexts were set when a tick began (a probe that faulted in the engine?)");
  }
  if (g_fail_next_tick == 3) {
    g_fail_next_tick = 0;
    game::text::Locked lock;
    game::binding::ContextArray empty{nullptr, 0, 0, nullptr};
    if (const auto set = game::binding::table().contexts.set_current) set(&empty);
    *reinterpret_cast<volatile int*>(8) = 1;
  }
  follow_game_language();
  // A screen that misuses the graph builder throws. Say what it was before the loader turns the core off: the
  // loader only knows that something was thrown.
  const auto begun = std::chrono::steady_clock::now();
  try {
    app::tick();
  } catch (const std::exception& e) {
    if (g_sv) g_sv->log("core: tick threw: %s", e.what());
    throw;
  }
  g_tick_ms[g_ticks % 120] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count();
  g_tick_at[g_ticks % 120] = begun;
  g_tick_frame[g_ticks % 120] = game::frame_counter();
  game::text::ended();
}

extern "C" CK3A_EXPORT void ck3a_stop(void) {
  app::stop();      // first: it removes the key filter, which is code in this library
  // then what a fault in the tick left in the game: a held game-state lock stops the simulation
  const std::string left = game::text::recover();
  if (!left.empty() && g_sv) g_sv->log("core: after the failed tick: %s", left.c_str());
  speech::stop();
  loc::current().log = nullptr;
  g_fail_next_tick = 0;
  g_sv = nullptr;
}

// Dev-server commands: /core?cmd=<name>&arg=<text>
static void command(const char* name, const char* arg, void* sink);

extern "C" CK3A_EXPORT void ck3a_command(const char* name, const char* arg, void* sink) {
  // A command that faults leaves its bracket open: the next tick's `begun` puts right what it left (game/text.h).
  if (!g_off) game::text::begun();
  command(name, arg, sink);
  if (!g_off) game::text::ended();
}

static void command(const char* name, const char* arg, void* sink) {
  const std::string cmd = name ? name : "";
  if (cmd == "status") {
    double total = 0, worst = 0;
    for (double ms : g_tick_ms) { total += ms; worst = ms > worst ? ms : worst; }
    g_sv->out(sink, "game build: %s\n%s\n", game::build::describe(g_build).c_str(),
              g_gave_up ? "THE LOADER GAVE UP AFTER REPEATED FAILURES: THE MOD IS OFF (`reload` starts it again)" : g_off ? "NOT A VERIFIED BUILD: THE MOD IS OFF" : game::build::verified(g_build) ? "a verified build" : "NOT VERIFIED, running because CK3ACCESS_ANY_BUILD is set");
    g_sv->out(sink, "tick cost over the last 120: %.2f ms average, %.2f ms worst (a frame at 60 a second is 16.7 ms)\n",
              total / 120, worst);
    if (g_ticks > 120) {
      const unsigned long newest = g_ticks % 120, oldest = (g_ticks + 1) % 120;
      const double seconds = std::chrono::duration<double>(g_tick_at[newest] - g_tick_at[oldest]).count();
      const int frames = (g_tick_frame[newest] - g_tick_frame[oldest]) & 0xffff;
      if (seconds > 0 && g_tick_frame[newest] >= 0 && g_tick_frame[oldest] >= 0)
        g_sv->out(sink, "called %.1f times a second over the last 119 ticks; the game drew %.1f interface frames a second in that time\n", 119 / seconds, frames / seconds);
      else if (seconds > 0)
        g_sv->out(sink, "called %.1f times a second over the last 119 ticks\n", 119 / seconds);
    }
    g_sv->out(sink, "ticks %lu\nspeech %s%s\ngame language %s\nspeaking %s\n", g_ticks, speech::status().c_str(),
              speech::muted() ? ", MUTED (recorded, not spoken; `voice on` to hear it)" : "",
              g_game_language.empty() ? "(not known yet)" : g_game_language.c_str(), loc::current().language().c_str());
  } else if (cmd == "say") {
    speech::speak_aloud(arg ? arg : "");   // debug only: the one place raw text is spoken; heard even when muted
    g_sv->out(sink, "queued\n");
  } else if (cmd == "voice") {
    const bool on = arg && !std::strcmp(arg, "on");
    // Kept in the process's environment so the choice survives a reload of this library, in a game started for
    // listening (`ck3.py play`, which sets neither variable) as much as in a dev run.
    if (on) platform::set_env("CK3ACCESS_VOICE", "1");
    else { platform::set_env("CK3ACCESS_VOICE", nullptr); platform::set_env("CK3ACCESS_MUTE", "1"); }
    speech::set_muted(!on);
    g_sv->out(sink, "voice %s\n", on ? "on" : "off: lines are recorded, not spoken");
  } else if (cmd == "paused") {   // who paused the game (the walk's "until" pauses only a running game)
    auto said = [](std::optional<bool> v) { return v ? (*v ? "yes" : "no") : "unknown"; };
    g_sv->out(sink, "by the player %s\nby an event %s\n", said(game::hud::manually_paused()),
              said(game::hud::paused_by_event()));
  } else if (cmd == "spoken") {
    g_sv->out(sink, "%s", speech::history(arg && *arg ? std::strtoul(arg, nullptr, 10) : 0).c_str());
  } else if (cmd == "dump") {
    // What the generic scan makes of the screen: every surface, bottom to top, with its rows.
    if (!game::ready()) { g_sv->out(sink, "the GUI layer is off\n"); return; }
    for (const game::Surface& surface : game::surfaces()) {
      g_sv->out(sink, "== %s / %s (order %d%s)\n", surface.layer.c_str(), surface.name.c_str(), surface.order, surface.window ? ", window" : "");
      static const char* const kKinds[] = {"text", "button", "toggle", "slider", "dropdown", "edit"};
      for (const game::Item& item : game::items(surface.widget)) {
        std::string state = item.value;
        if (item.kind == game::Kind::Toggle) state = item.checked ? "on" : "off";
        if (item.selected) state = *item.selected ? "pressed in" : "not pressed in";
        g_sv->out(sink, "  %s%s %s%s%s    [%s]\n", kKinds[static_cast<int>(item.kind)], item.disabled ? " DISABLED" : "",
                  item.label.empty() ? "(no label)" : item.label.c_str(), state.empty() ? "" : " = ", state.c_str(),
                  item.key.c_str());
      }
    }
  } else if (cmd == "layers") {
    // The top of the widget tree as it is: every layer of the root and what hangs from each. For when `dump` is
    // empty and the question is whether the tree is being read at all.
    if (!game::ready()) { g_sv->out(sink, "the GUI layer is off\n"); return; }
    const game::Widget root = game::root();
    if (!root) { g_sv->out(sink, "no root widget (the interface does not exist yet, or the layout check failed)\n"); return; }
    for (game::Widget layer : game::children(root)) {
      const std::vector<game::Widget> kids = game::children(layer);
      g_sv->out(sink, "%s '%s'%s: %zu children\n", game::class_name(layer).c_str(), game::name(layer).c_str(),
                game::hidden(layer) ? " [hidden]" : "", kids.size());
      for (game::Widget kid : kids)
        g_sv->out(sink, "    %s '%s'%s, %zu children\n", game::class_name(kid).c_str(), game::name(kid).c_str(),
                  game::hidden(kid) ? " [hidden]" : "", game::children(kid).size());
    }
  } else if (cmd == "frontend") {
    // What the mod reads of the front end's own state (game/frontend.h).
    const std::optional<bool> listed = game::frontend::saves_listed();
    g_sv->out(sink, "the list of saves: %s\n", !listed ? "cannot be read here" : *listed ? "read" : "not read yet");
  } else if (cmd == "loc") {
    // The game's own text for one of its localization keys.
    const std::string text = game::localize(arg ? arg : "");
    g_sv->out(sink, "%s\n", text.empty() ? "(no such key)" : text.c_str());
  } else if (cmd == "click") {
    // Dev: the game's own click on the first visible button of that .gui name, as the mod's Enter does it. What
    // `ck3.py quit` presses on Windows (`exit_game_button`); the caller answers for what the button does.
    if (!game::ready()) { g_sv->out(sink, "the GUI layer is off\n"); return; }
    const game::Widget root = game::root();
    const game::Widget w = root && arg && *arg ? game::find(root, arg) : nullptr;
    if (!w || !game::is_button(w)) g_sv->out(sink, "no visible button named '%s'\n", arg ? arg : "");
    else if (game::disabled(w)) g_sv->out(sink, "'%s' is disabled: not clicked\n", arg);
    else { game::click(w); g_sv->out(sink, "clicked %s '%s'\n", game::class_name(w).c_str(), arg); }
  } else if (cmd == "sound") {
    // Dev: plays one of the game's sound events (game/audio.h): `sound event:/SFX/UI/Generic/sfx_ui_generic_close`.
    game::audio::play(arg && *arg ? arg : game::audio::kWindowShow);
    g_sv->out(sink, "played %s\n", arg && *arg ? arg : game::audio::kWindowShow);
  } else if (cmd == "charlist") {
    // Dev: the entries behind the first shown grid of that name (game/character_list.h), each with an expression
    // evaluated for its character: `characters_grid|[CHARACTER.GetUINameNoTooltip]`.
    const std::string a = arg ? arg : "";
    const std::size_t bar = a.find('|');
    const game::Widget root = game::ready() ? game::root() : nullptr;
    const game::Widget grid = root ? game::find(root, a.substr(0, bar)) : nullptr;
    if (!grid) { g_sv->out(sink, "no shown widget named '%s'\n", a.substr(0, bar).c_str()); return; }
    if (!game::character_list::is_character_grid(grid)) { g_sv->out(sink, "not a list of characters\n"); return; }
    for (const std::string& k : game::character_list::sort_keys(grid))
      g_sv->out(sink, "sort option: %s = %s\n", k.c_str(), game::localize(k).c_str());
    for (const game::GridItem& gi : game::grid_items(grid))
      g_sv->out(sink, "built: column %d row %d, %s\n", gi.column, gi.row, game::class_name(gi.widget).c_str());
    const std::string expr = bar == std::string::npos ? "[CHARACTER.GetUINameNoTooltip]" : a.substr(bar + 1);
    for (const game::character_list::Entry& e : game::character_list::entries(grid)) {
      std::string said;
      {
        game::text::Locked lock;
        said = game::text::evaluate_for(game::character_list::character(e.id), expr);
      }
      const std::optional<int> op = game::character_list::opinion(grid, e.id);
      for (const std::string& t : game::character_list::traits(grid, e.id)) said += " [" + game::speakable(t) + "]";
      g_sv->out(sink, "%d %u: %s%s\n", e.index, e.id, said.c_str(), op ? (" (opinion " + std::to_string(*op) + ")").c_str() : "");
    }
  } else if (cmd == "shot") {
    g_sv->out(sink, "%s\n", game::screenshot(arg ? arg : "") ? "queued" : "the game's screenshot functions were not found");
  } else if (cmd == "fail") {
    g_fail_next_tick = arg && !std::strcmp(arg, "fault") ? 2 : arg && !std::strcmp(arg, "fault_locked") ? 3 : 1;
    g_sv->out(sink, "the next tick will %s\n", g_fail_next_tick == 3 ? "fault holding the game-state lock" : g_fail_next_tick == 2 ? "fault" : "throw");
  } else if (cmd == "silence") {
    speech::silence();
    g_sv->out(sink, "silenced\n");
  } else if (cmd == "rowcheck") {   // the binding checked row by row (game/rowcheck.h): after carrying rows to a build
    const std::string report = game::rowcheck();
    for (std::size_t from = 0; from < report.size();) {   // line by line: one call to the printer carries at most 8 KB
      std::size_t to = report.find('\n', from);
      to = to == std::string::npos ? report.size() : to + 1;
      g_sv->out(sink, "%.*s", static_cast<int>(to - from), report.data() + from);
      from = to;
    }
  } else if (app::command(cmd, arg ? arg : "", sink)) {
  } else {
    g_sv->out(sink, "unknown command '%s'. status, say, voice on|off, spoken [since], silence, dump, layers, loc KEY, click NAME, shot PATH, screens, nav, key NAME, type TEXT\n", cmd.c_str());
  }
}
