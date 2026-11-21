#include "game/text.h"
#include "game/record.h"

#include "game/binding.h"

namespace ck3::game::text {

bool available() {
  const binding::Table& t = binding::table();
  return t.text_missing.empty() && t.text.lock && t.text.unlock && t.text.localize_character;
}

std::string evaluate(std::string_view expression) { return evaluate_for(nullptr, expression); }

static std::string evaluate_for_read(const void* character, std::string_view expression, const char* scope) {
  if (!available() || expression.empty() || !scope || std::string_view(scope).size() != 9) return {};
  const binding::TextEngine& e = binding::table().text;
  alignas(16) unsigned char lock[binding::kGameStateLockRoom] = {};
  e.lock(lock, 1, "ck3access text");
  const binding::StringView view{expression.data(), static_cast<int32_t>(expression.size()), 0, {}};
  // CHARACTER bound to `character`; null binds it to nothing (expressions that start from GetPlayer)
  std::string out = e.localize_character(&view, nullptr, scope, &character);
  e.unlock(lock);
  return out;
}

std::string evaluate_for(const void* character, std::string_view expression, const char* scope) {
  return record::kept("text.evaluate_for", character, std::string(scope ? scope : "") + "|" + std::string(expression), evaluate_for_read(character, expression, scope));
}

static_assert(binding::kGameStateLockRoom <= 0x48, "Locked's room");

Locked::Locked() {
  if (!available()) return;
  binding::table().text.lock(room_, 1, "ck3access text");
  held_ = true;
}

Locked::~Locked() {
  if (held_) binding::table().text.unlock(room_);
}

}  // namespace ck3::game::text
