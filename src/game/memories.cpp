#include "game/memories.h"
#include "game/record.h"

#include <cstring>

#include "game/binding.h"

namespace ck3::game::memories {

static std::optional<bool> newest_first_read() {
  const binding::Table& t = binding::table();
  if (!t.toasts.ingame_handler || !binding::known(t.at.ingame_views) || t.at.memories_view < 0 ||
      !binding::known(t.at.memories_descending))
    return std::nullopt;
  const unsigned char* ingame = static_cast<const unsigned char*>(t.toasts.ingame_handler());
  if (!ingame) return std::nullopt;
  void* view = nullptr;
  std::memcpy(&view, ingame + t.at.ingame_views + static_cast<size_t>(t.at.memories_view) * sizeof(void*), sizeof view);
  if (!view || binding::class_name(view) != "CMemoriesWindow") return std::nullopt;
  unsigned char b = 0;
  std::memcpy(&b, static_cast<const unsigned char*>(view) + t.at.memories_descending, 1);
  return b != 0;
}

std::optional<bool> newest_first() {
  return record::kept("memories.newest_first", nullptr, "", newest_first_read());
}

}  // namespace ck3::game::memories
