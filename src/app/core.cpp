// The mod's core library: everything the mod does, loaded into the game by the loader (host.h) and replaceable while
// the game runs. This file is its four entry points and the per-frame order of work.
//
// STATUS 2026-11-18: compiles; NOT YET RUN in the game. So far it starts speech, follows the game's language, says it
// has loaded, and answers the dev server. No screen is modelled yet.
#include <cstring>
#include <string>

#include "app/speech.h"
#include "core/controls.h"
#include "core/loc.h"
#include "host.h"

using namespace ck3;

namespace {

const Services* g_sv = nullptr;
unsigned long g_ticks = 0;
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

extern "C" __attribute__((visibility("default"))) int ck3a_start(const Services* sv) {
  if (!sv || sv->abi != kServicesAbi) return 1;
  g_sv = sv;
  g_ticks = 0;
  loc::current().log = [](std::string_view m) { g_sv->log("loc: %.*s", static_cast<int>(m.size()), m.data()); };
  loc::current().set_root(std::string(sv->dir) + "/locale");
  core::controls::install_announcer_wording();
  g_current_language = reinterpret_cast<const char* (*)()>(sv->sym("_LocalizeGetCurrentLanguage"));
  if (!g_current_language) sv->log("core: LocalizeGetCurrentLanguage not found; speaking English");
  follow_game_language();
  speech::start(sv->dir, [](const std::string& m) { g_sv->log("%s", m.c_str()); });
  speech::speak(loc::text("mod.loaded"), false);
  return 0;
}

extern "C" __attribute__((visibility("default"))) void ck3a_tick(void) {
  g_ticks++;
  follow_game_language();
}

extern "C" __attribute__((visibility("default"))) void ck3a_stop(void) {
  speech::stop();
  loc::current().log = nullptr;
  g_sv = nullptr;
}

// Dev-server commands: /core?cmd=<name>&arg=<text>
extern "C" __attribute__((visibility("default"))) void ck3a_command(const char* name, const char* arg, void* sink) {
  const std::string cmd = name ? name : "";
  if (cmd == "status") {
    g_sv->out(sink, "ticks %lu\nspeech %s\ngame language %s\nspeaking %s\n", g_ticks, speech::status().c_str(),
              g_game_language.empty() ? "(not known yet)" : g_game_language.c_str(), loc::current().language().c_str());
  } else if (cmd == "say") {
    speech::speak(arg ? arg : "", true);   // debug only: the one place raw text is spoken
    g_sv->out(sink, "queued\n");
  } else if (cmd == "spoken") {
    g_sv->out(sink, "%s", speech::history(arg && *arg ? std::strtoul(arg, nullptr, 10) : 0).c_str());
  } else if (cmd == "silence") {
    speech::silence();
    g_sv->out(sink, "silenced\n");
  } else {
    g_sv->out(sink, "unknown command '%s'. status, say, spoken [since], silence\n", cmd.c_str());
  }
}
