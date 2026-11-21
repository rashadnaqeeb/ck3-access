// The keys' names and SDL key codes (game/keys.h): no SDL and no binding, so the replay (tests/replay) has them too.
#include <cstdlib>
#include <string>

#include "game/keys.h"

namespace ck3::game::keys {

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
