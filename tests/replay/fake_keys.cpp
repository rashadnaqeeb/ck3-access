// The replay's keyboard (game/keys.h): keys pushed by the replay (`app::command("key", ...)`, as `ck3.py key`
// does in the game) arrive in the next frame as a press and a release, with the modifiers given, the way the SDL
// filter of keys.cpp records a pushed key. A key the mod hands to the game is written down (fake_game.h, calls).
#include <string>
#include <unordered_set>

#include "game/keys.h"
#include "replay/fake_game.h"

namespace ck3::game::keys {
namespace {

struct Mods {
  bool ctrl = false, shift = false, alt = false, other = false;
};
struct State {
  std::unordered_set<int> pressed, released;
  std::u16string typed;
  Mods mods;
  bool any_press = false;
};
State g_pending, g_frame;

class Source : public core::KeySource {
 public:
  bool just_pressed(int key) const override { return g_frame.pressed.count(key) != 0; }
  bool held(int key) const override { return g_frame.pressed.count(key) != 0; }
  bool released(int key) const override { return g_frame.released.count(key) != 0; }
  bool ctrl() const override { return g_frame.mods.ctrl; }
  bool shift() const override { return g_frame.mods.shift; }
  bool alt() const override { return g_frame.mods.alt; }
  bool other() const override { return g_frame.mods.other; }
};
Source g_source;

void append_utf16(std::u16string& out, const std::string& utf8) {
  const auto* s = reinterpret_cast<const unsigned char*>(utf8.c_str());
  while (*s) {
    char32_t cp;
    int extra;
    if (*s < 0x80) { cp = *s; extra = 0; }
    else if ((*s & 0xE0) == 0xC0) { cp = *s & 0x1F; extra = 1; }
    else if ((*s & 0xF0) == 0xE0) { cp = *s & 0x0F; extra = 2; }
    else if ((*s & 0xF8) == 0xF0) { cp = *s & 0x07; extra = 3; }
    else { s++; continue; }
    s++;
    for (; extra > 0 && (*s & 0xC0) == 0x80; extra--, s++) cp = (cp << 6) | (*s & 0x3F);
    if (extra != 0) continue;
    if (cp >= 0x10000) {
      cp -= 0x10000;
      out += static_cast<char16_t>(0xD800 + (cp >> 10));
      out += static_cast<char16_t>(0xDC00 + (cp & 0x3FF));
    } else {
      out += static_cast<char16_t>(cp);
    }
  }
}

}  // namespace

bool install(const Services*, std::string*) { return true; }
void remove() {}
void set_owner(bool) {}
void set_text_entry(bool) {}
void set_reserved(std::vector<core::Chord>) {}
void set_game_keys(bool) {}

void begin_frame() {
  g_frame = std::move(g_pending);
  g_pending = State{};
}

const core::KeySource& source() { return g_source; }
const std::u16string& typed() { return g_frame.typed; }
bool escape_pressed() { return g_frame.pressed.count(Escape) != 0; }
bool any_pressed() { return g_frame.any_press; }

void pass_to_game(int scancode) { replay::world().calls.push_back("key to the game " + std::to_string(scancode)); }

bool give_shortcut(int scancode, unsigned modifiers) {
  replay::world().calls.push_back("shortcut " + std::to_string(scancode) + " modifiers " + std::to_string(modifiers));
  return false;
}

bool push(int scancode, bool ctrl, bool shift, bool alt, bool cmd) {
  if (scancode < 0) return false;
  g_pending.pressed.insert(scancode);
  g_pending.released.insert(scancode);
  g_pending.any_press = true;
  // as keys.cpp's mods_of on the Mac: Command is Ctrl only with an arrow, and otherwise a key no chord matches
  const bool arrow = scancode >= Right && scancode <= Up;
  g_pending.mods = {ctrl || (cmd && arrow), shift, alt, cmd && !arrow};
  return true;
}

bool push_text(const std::string& utf8) {
  if (utf8.empty()) return false;
  append_utf16(g_pending.typed, utf8);
  return true;
}

}  // namespace ck3::game::keys
