#include "game/text.h"

#include "game/binding.h"

namespace ck3::game::text {

bool available() {
  const binding::Table& t = binding::table();
  return t.text_missing.empty() && t.text.lock && t.text.unlock && t.text.localize_character;
}

std::string evaluate(std::string_view expression) {
  if (!available() || expression.empty()) return {};
  const binding::TextEngine& e = binding::table().text;
  alignas(16) unsigned char lock[binding::kGameStateLockRoom] = {};
  e.lock(lock, 1, "ck3access text");
  const binding::StringView view{expression.data(), static_cast<int32_t>(expression.size()), 0, {}};
  const void* const nobody = nullptr;   // CHARACTER is bound to nothing: the mod's expressions start from GetPlayer
  std::string out = e.localize_character(&view, nullptr, "CHARACTER", &nobody);
  e.unlock(lock);
  return out;
}

}  // namespace ck3::game::text
