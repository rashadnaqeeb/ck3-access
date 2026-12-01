// ck3replay: the mod's real screens (src/app) run against a snapshot of the game's interface (app/snapshot.h)
// with no game. tools/replay.py runs it over every snapshot and compares what it prints with what it printed before.
//
//   ck3replay SNAPSHOT.json [--keys "down down enter"] [--fail SCREEN] [--mod SPEC] [--locale DIR]
// (--fail: that screen reports a missing part, as `core fail_screen` makes it: to see it give up)
// (--mod: another mod's change to the interface, made to the snapshot first: fake_game.h, mutate)
//
// It starts the mod as the game would, lets it run until its reading of the screen stands still, puts back the mod's
// own state the snapshot recorded (its open screens, the row focus was on), then presses each key (as `ck3.py key`
// does) and lets the reading settle again. It prints, in sections: the reading (`core nav contexts`), the reading
// the game gave when the snapshot was taken, what was spoken after the keys began, what the mod asked the game to
// do, and every question the snapshot had no answer to.
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "app/mod_settings.h"
#include "app/app.h"
#include "app/mod_screen.h"
#include "app/speech.h"
#include "core/control_id.h"
#include "core/controls.h"
#include "core/loc.h"
#include "game/answers_json.h"
#include "host.h"
#include "app/map_view.h"
#include "replay/fake_game.h"

using namespace ck3;

namespace {

std::vector<std::string> g_log;

void out(void* sink, const char* fmt, ...) {
  char buf[16384];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  static_cast<std::string*>(sink)->append(buf);
}

void log(const char* fmt, ...) {
  char buf[4096];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  g_log.emplace_back(buf);
}

std::string command(const std::string& name, const std::string& arg) {
  std::string sink;
  app::command(name, arg, &sink);
  return sink;
}

void tick() {
  replay::world().frame++;
  app::tick();
}

// Runs the mod until its reading has stood still for three ticks in a row (at least ten ticks: the surfaces are
// read every third, and a screen's first landing takes a render).
void settle() {
  std::string last;
  int same = 0;
  for (int i = 0; i < 200; ++i) {
    tick();
    const std::string now = command("nav", "contexts");
    same = now == last ? same + 1 : 0;
    last = now;
    if (i >= 10 && same >= 3) return;
  }
}

std::vector<std::string> split(const std::string& s) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == ' ') { if (!cur.empty()) out.push_back(cur); cur.clear(); }
    else cur += c;
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

}  // namespace

int main(int argc, char** argv) {
  bool bindings_only = false;
  std::string snapshot, keys, fail, mod_spec, locale = std::string(CK3ACCESS_SOURCE_DIR) + "/locale";
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--keys" && i + 1 < argc) keys = argv[++i];
    else if (a == "--fail" && i + 1 < argc) fail = argv[++i];
    else if (a == "--mod" && i + 1 < argc) mod_spec = argv[++i];
    else if (a == "--bindings") bindings_only = true;
    else if (a == "--locale" && i + 1 < argc) locale = argv[++i];
    else snapshot = a;
  }
  if (bindings_only) {   // the mod's key bindings, with no snapshot: for tools/lint.py
    Services sv{};
    sv.abi = kServicesAbi;
    sv.out = out;
    sv.log = log;
    sv.arg = "";
    sv.dir = "";
    app::start(&sv);
    for (const std::string& b : app::bindings()) std::printf("%s\n", b.c_str());
    app::stop();
    return 0;
  }
  if (snapshot.empty()) {
    std::fprintf(stderr, "usage: ck3replay SNAPSHOT.json [--keys \"down enter\"] [--locale DIR]\n");
    return 2;
  }
  std::string error;
  if (!replay::load(snapshot, error)) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return 2;
  }
  if (!mod_spec.empty() && !replay::mutate(mod_spec, error)) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return 2;
  }
  const core::Json& mod = replay::world().mod;
  loc::current().set_root(locale);
  if (const std::string language = game::answers::string_of(mod.get("language")); !language.empty())
    loc::current().set_language(language);
  core::controls::install_announcer_wording();

  Services sv{};
  sv.abi = kServicesAbi;
  sv.out = out;
  sv.log = log;
  sv.arg = "";
  sv.dir = "";
  app::start(&sv);
  if (!fail.empty()) command("fail_screen", fail);   // that screen reports a missing part (`core fail_screen`)
  // The mod's own state when the snapshot was taken.
  app::map_view::restore(game::answers::string_of(mod.get("map_place")));
  app::mod_settings::restore(game::answers::string_of(mod.get("settings_screen")),
                             game::answers::string_of(mod.get("settings")));
  settle();
  if (const core::Json* open = mod.get("mod_screens"))
    for (const core::Json& k : open->array) {
      app::mod_screens::toggle(game::answers::string_of(&k));
      settle();
    }
  if (const std::string row = game::answers::string_of(mod.get("focused_row")); !row.empty()) {
    app::place_focus(core::ControlId::structural(core::Key(row)));
    settle();
  }
  const std::string before = speech::history(0);   // "cursor: N" first
  const std::size_t spoken_from = std::stoul(before.substr(8, before.find('\n') - 8));
  const std::size_t calls_from = replay::world().calls.size();
  for (const std::string& k : split(keys)) {
    command("key", k);
    settle();
  }

  std::string spoken = speech::history(spoken_from);
  spoken = spoken.substr(spoken.find('\n') + 1);   // the cursor line
  std::printf("== reading\n%s", command("nav", "contexts").c_str());
  std::printf("== reading in the game\n%s", replay::world().reading.c_str());
  std::printf("== spoken\n%s", spoken.c_str());
  std::printf("== game calls\n");
  // A call repeated on every tick (a toast held while it shows) once: how many ticks the replay ran is not the code's.
  const std::vector<std::string>& calls = replay::world().calls;
  for (std::size_t i = calls_from; i < calls.size(); ++i)
    if (i == calls_from || calls[i] != calls[i - 1]) std::printf("%s\n", calls[i].c_str());
  std::printf("== not recorded\n");
  std::vector<std::string> seen;
  for (const std::string& m : replay::world().missing) {
    bool dup = false;
    for (const std::string& s : seen) dup = dup || s == m;
    if (dup) continue;
    seen.push_back(m);
    std::printf("%s\n", m.c_str());
  }
  std::printf("== log\n");
  for (const std::string& l : g_log) std::printf("%s\n", l.c_str());
  app::stop();
  return 0;
}
