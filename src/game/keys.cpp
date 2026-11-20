#include "game/keys.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <unordered_set>
#include <vector>

#include "game/binding.h"
#include "game/gui.h"
#include "host.h"

namespace ck3::game::keys {
namespace {

// SDL 2 event layouts (SDL_KeyboardEvent, SDL_TextInputEvent); SDL_Event is a 56-byte union. The game links SDL
// 2.26.5 statically, so these are fixed for a game build.
struct KeyEvent {
  uint32_t type, timestamp, window_id;
  uint8_t state, repeat, pad2, pad3;
  int32_t scancode, sym;
  uint16_t mod;
  uint32_t unused;
  uint8_t rest[24];
};
struct TextEvent {
  uint32_t type, timestamp, window_id;
  char text[32];
  uint8_t rest[12];
};
constexpr uint32_t kKeyDown = 0x300, kKeyUp = 0x301, kTextInput = 0x303;
constexpr uint16_t kModShift = 0x0003, kModCtrl = 0x00C0, kModAlt = 0x0300, kModGui = 0x0C00;

// The modifiers as the mod's chords know them. Ctrl is Ctrl on both platforms (Command+Q must stay the Mac's quit,
// never the mod's Ctrl+Q); on the Mac Command stands in for Ctrl ONLY with the arrows, where Ctrl+arrows belong to
// Mission Control (the user, 2026-11-20). Command (or the Windows key) with anything else is `other`: no chord.
struct Mods {
  bool ctrl = false, shift = false, alt = false, other = false;
};
bool is_arrow(int scancode) { return scancode >= Right && scancode <= Up; }
bool is_function_key(int scancode) { return scancode >= F1 && scancode <= F1 + 11; }
Mods mods_of(int scancode, uint16_t mod) {
  Mods m;
  const bool gui = (mod & kModGui) != 0;
  m.shift = (mod & kModShift) != 0;
  m.alt = (mod & kModAlt) != 0;
#ifdef __APPLE__
  m.ctrl = (mod & kModCtrl) != 0 || (gui && is_arrow(scancode));
  m.other = gui && !is_arrow(scancode);
#else
  m.ctrl = (mod & kModCtrl) != 0;
  m.other = gui;
#endif
  return m;
}

typedef int (*Filter)(void* userdata, void* event);

std::mutex g_mutex;   // the filter runs wherever SDL pumps or pushes events
const binding::Sdl& sdl = binding::table().sdl;   // the game's own SDL (game/binding.h)
Filter g_previous = nullptr;
void* g_previous_userdata = nullptr;
bool g_installed = false;
bool g_owner = false;
bool g_text_entry = false;   // a text field of the game's is being typed into: see set_text_entry
bool g_passing = false;   // inside pass_to_game: our own pushed events go straight to the game
bool g_game_keys = false;   // see set_game_keys
std::vector<core::Chord> g_reserved;   // see set_reserved
std::unordered_set<int> g_eaten, g_given;   // keys whose press was kept from the game / given to it past the owner

struct State {
  std::unordered_set<int> pressed, released;
  std::u16string typed;
  Mods press_mods;   // the modifiers at the last press
  bool any_press = false;
};
State g_pending, g_frame;
std::unordered_set<int> g_held;
Mods g_mods;

uint16_t held_mods() {
  uint16_t m = 0;
  if (g_held.count(LeftCtrl) || g_held.count(RightCtrl)) m |= kModCtrl;
  if (g_held.count(LeftGui) || g_held.count(RightGui)) m |= kModGui;
  if (g_held.count(LeftShift) || g_held.count(RightShift)) m |= kModShift;
  if (g_held.count(LeftAlt) || g_held.count(RightAlt)) m |= kModAlt;
  return m;
}

void append_utf16(std::u16string& out, const char* utf8) {
  const auto* s = reinterpret_cast<const unsigned char*>(utf8);
  while (*s) {
    uint32_t cp;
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

int filter(void* userdata, void* event) {
  uint32_t type;
  std::memcpy(&type, event, sizeof type);
  if (type != kKeyDown && type != kKeyUp && type != kTextInput) return g_previous ? g_previous(g_previous_userdata, event) : 1;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_passing) return 1;
  if (type == kTextInput) {
    append_utf16(g_pending.typed, static_cast<TextEvent*>(event)->text);
    return g_owner && !g_text_entry ? 0 : 1;
  }
  const auto* e = static_cast<const KeyEvent*>(event);
  const int code = e->scancode;
  const uint16_t mods_now = static_cast<uint16_t>(held_mods() | (e->mod & (kModCtrl | kModGui | kModShift | kModAlt)));
  if (type == kKeyDown) {
    g_held.insert(code);
    if (!e->repeat) {   // the input layer repeats on its own clock
      g_pending.pressed.insert(code);
      g_pending.press_mods = mods_of(code, mods_now);
      g_pending.any_press = true;
    }
  } else {
    g_held.erase(code);
    g_pending.released.insert(code);
  }
  // A key's release goes where its press went.
  if (type == kKeyUp) {
    if (g_eaten.erase(code)) return 0;
    if (g_given.erase(code)) return 1;
  }
  const Mods m = mods_of(code, mods_now);
  const bool reserved = !m.other && std::any_of(g_reserved.begin(), g_reserved.end(), [&](const core::Chord& c) {
    return c.key == code && c.ctrl == m.ctrl && c.shift == m.shift && c.alt == m.alt;
  });
  if (reserved) {   // the mod's own key, whoever has the keyboard and while a field is typed into
    if (type == kKeyDown) g_eaten.insert(code);
    return 0;
  }
  if (g_owner && g_text_entry)
    return code == Escape || code == Return || code == KeypadEnter || code == Tab ? 0 : 1;
  if (g_owner && g_game_keys && (is_function_key(code) || m.alt)) {   // the game's own window keys
    if (type == kKeyDown) g_given.insert(code);
    return 1;
  }
  return g_owner ? 0 : 1;
}

class Source : public core::KeySource {
 public:
  bool just_pressed(int key) const override { return g_frame.pressed.count(key) != 0; }
  bool held(int key) const override { return g_frame.pressed.count(key) != 0 || g_held.count(key) != 0; }
  bool released(int key) const override { return g_frame.released.count(key) != 0; }
  bool ctrl() const override { return g_mods.ctrl; }
  bool shift() const override { return g_mods.shift; }
  bool alt() const override { return g_mods.alt; }
  bool other() const override { return g_mods.other; }
};
Source g_source;

KeyEvent make_key(uint32_t type, int scancode, uint16_t mod) {
  KeyEvent e{};
  e.type = type;
  e.timestamp = sdl.ticks ? sdl.ticks() : 0;
  e.state = type == kKeyDown;
  e.scancode = scancode;
  e.sym = key_code(scancode);
  e.mod = mod;
  return e;
}

}  // namespace

int key_code(int scancode) {
  // The key code SDL pairs with the scancode on a US layout: the character for keys that type one, else the
  // scancode with SDL's "no character" bit.
  if (scancode >= A && scancode <= Z) return 'a' + (scancode - A);
  if (scancode >= Digit1 && scancode <= Digit0) return scancode == Digit0 ? '0' : '1' + (scancode - Digit1);
  switch (scancode) {
    case Escape: return 27;
    case Return: return 13;
    case Tab: return 9;
    case Space: return 32;
    case Backspace: return 8;
    case Delete: return 127;
    case Comma: return ',';
    default: return scancode | (1 << 30);
  }
}

bool give_shortcut(int scancode, unsigned modifiers) {
  if (scancode < 0) return false;
  const bool taken = game::run_shortcut(key_code(scancode), modifiers);
  // The game re-arms some shortcuts only when their key comes up (pause waits for Space's release); the player's
  // own release never reaches it while the mod owns the keyboard.
  if (g_installed) {
    KeyEvent up = make_key(kKeyUp, scancode, 0);
    { std::lock_guard<std::mutex> lock(g_mutex); g_passing = true; }
    sdl.push_event(&up);
    { std::lock_guard<std::mutex> lock(g_mutex); g_passing = false; }
  }
  return taken;
}

bool install(const Services* sv, std::string* error) {
  if (!binding::table().sdl_missing.empty()) {
    if (error) *error = "not found in the game: " + binding::table().sdl_missing;
    return false;
  }
  g_previous = nullptr;
  g_previous_userdata = nullptr;
  sdl.get_event_filter(&g_previous, &g_previous_userdata);
  g_pending = State{};
  g_frame = State{};
  g_held.clear();
  g_owner = false;
  g_text_entry = false;
  g_game_keys = false;
  g_reserved.clear();
  g_eaten.clear();
  g_given.clear();
  sdl.set_event_filter(filter, nullptr);
  g_installed = true;
  return true;
}

void remove() {
  if (!g_installed) return;
  sdl.set_event_filter(g_previous, g_previous_userdata);
  g_installed = false;
}

void set_owner(bool mod_owns) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_owner = mod_owns;
}

void set_text_entry(bool on) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_text_entry = on;
}

void set_reserved(std::vector<core::Chord> chords) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_reserved = std::move(chords);
}

void set_game_keys(bool on) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_game_keys = on;
}

void begin_frame() {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_frame = std::move(g_pending);
  g_pending = State{};
  if (g_frame.any_press) {
    g_mods = g_frame.press_mods;
  } else {   // a key held down (its repeat): Command counts as Ctrl while an arrow is held
    int arrow = 0;
    for (int k = Right; k <= Up; k++)
      if (g_held.count(k)) arrow = k;
    g_mods = mods_of(arrow, held_mods());
  }
}

const core::KeySource& source() { return g_source; }
const std::u16string& typed() { return g_frame.typed; }
bool escape_pressed() { return g_frame.pressed.count(Escape) != 0; }
bool any_pressed() { return g_frame.any_press; }

void pass_to_game(int scancode) {
  if (!g_installed) return;
  KeyEvent down = make_key(kKeyDown, scancode, 0), up = make_key(kKeyUp, scancode, 0);
  { std::lock_guard<std::mutex> lock(g_mutex); g_passing = true; }
  sdl.push_event(&down);
  sdl.push_event(&up);
  { std::lock_guard<std::mutex> lock(g_mutex); g_passing = false; }
}

bool push(int scancode, bool ctrl, bool shift, bool alt, bool cmd) {
  if (!g_installed || scancode < 0) return false;
  const uint16_t mod =
      static_cast<uint16_t>((ctrl ? 0x0040 : 0) | (shift ? 0x0001 : 0) | (alt ? 0x0100 : 0) | (cmd ? 0x0400 : 0));
  KeyEvent down = make_key(kKeyDown, scancode, mod), up = make_key(kKeyUp, scancode, mod);
  sdl.push_event(&down);
  sdl.push_event(&up);
  return true;
}

bool push_text(const std::string& utf8) {
  if (!g_installed || utf8.empty() || utf8.size() >= 32) return false;
  TextEvent e{};
  e.type = kTextInput;
  e.timestamp = sdl.ticks ? sdl.ticks() : 0;
  std::memcpy(e.text, utf8.data(), utf8.size());
  sdl.push_event(&e);
  return true;
}

int by_name(const std::string& name) {
  static const struct { const char* name; int code; } kNames[] = {
      {"up", Up}, {"down", Down}, {"left", Left}, {"right", Right}, {"tab", Tab}, {"home", Home}, {"end", End},
      {"enter", Return}, {"backspace", Backspace}, {"delete", Delete}, {"escape", Escape}, {"space", Space},
      {"pageup", PageUp}, {"pagedown", PageDown}};
  for (const auto& n : kNames)
    if (name == n.name) return n.code;
  if (name.size() == 1 && name[0] >= 'a' && name[0] <= 'z') return A + (name[0] - 'a');
  if (name.size() == 1 && name[0] >= '1' && name[0] <= '9') return Digit1 + (name[0] - '1');
  if (name == "0") return Digit0;
  if (name == "comma") return Comma;
  if (name.size() >= 2 && name[0] == 'f' && name[1] >= '1' && name[1] <= '9') {
    const int n = std::atoi(name.c_str() + 1);
    if (n >= 1 && n <= 12) return F1 + n - 1;
  }
  return -1;
}

}  // namespace ck3::game::keys
