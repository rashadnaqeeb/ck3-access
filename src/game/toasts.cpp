#include "game/toasts.h"
#include "game/record.h"

#include <cstring>

#include "game/binding.h"

namespace ck3::game::toasts {
namespace {

// The toast handler of the in-game interface, checked to be one before anything is read through it or called.
void* handler() {
  const binding::Table& t = binding::table();
  if (!t.toasts_missing.empty() || !t.toasts.ingame_handler || !binding::known(t.at.ingame_views) || t.at.toast_view < 0)
    return nullptr;
  const unsigned char* ingame = static_cast<const unsigned char*>(t.toasts.ingame_handler());
  if (!ingame) return nullptr;
  void* toasts = nullptr;
  std::memcpy(&toasts, ingame + t.at.ingame_views + static_cast<size_t>(t.at.toast_view) * sizeof(void*), sizeof toasts);
  if (!toasts || binding::class_name(toasts) != "CToastMessageHandler") return nullptr;
  return toasts;
}

}  // namespace

static int count_read() {
  const binding::Table& t = binding::table();
  if (!t.toasts_missing.empty() || !binding::known(t.at.toast_count)) return -1;
  if (!t.toasts.ingame_handler || !t.toasts.ingame_handler()) return 0;
  void* h = handler();
  if (!h) return -1;
  int n = 0;
  std::memcpy(&n, static_cast<const unsigned char*>(h) + t.at.toast_count, sizeof n);
  return n;
}

int count() {
  return record::kept("toasts.count", nullptr, "", count_read());
}

void hold() {
  if (void* h = handler()) binding::table().toasts.start_delaying(h);
}

void release() {
  if (void* h = handler()) binding::table().toasts.stop_delaying(h);
}

void dismiss() {
  if (void* h = handler()) binding::table().toasts.dismiss(h);
}

}  // namespace ck3::game::toasts
