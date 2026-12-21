#include "game/text.h"
#include "game/record.h"

#include "game/binding.h"

#include <cstdint>
#include <cstring>

namespace ck3::game::text {

bool available() {
  const binding::Table& t = binding::table();
  return t.text_missing.empty() && t.text.lock && t.text.unlock && t.text.localize_character;
}

std::string evaluate(std::string_view expression) { return evaluate_for(nullptr, expression); }

static std::string evaluate_for_read(const void* character, std::string_view expression, const char* scope) {
  if (!available() || expression.empty() || !scope || std::string_view(scope).size() != 9) return {};
  const binding::TextEngine& e = binding::table().text;
  Locked lock;
  const binding::StringView view{expression.data(), static_cast<int32_t>(expression.size()), 0, {}};
  // CHARACTER bound to `character`; null binds it to nothing (expressions that start from GetPlayer)
  return e.localize_character(&view, nullptr, scope, &character);
}

std::string evaluate_for(const void* character, std::string_view expression, const char* scope) {
  return record::kept("text.evaluate_for", character, std::string(scope ? scope : "") + "|" + std::string(expression), evaluate_for_read(character, expression, scope));
}

namespace {
template <class T>
T at(const void* base, size_t offset) {
  T v;
  std::memcpy(&v, static_cast<const unsigned char*>(base) + offset, sizeof v);
  return v;
}

bool contexts_available() {
  const binding::Table& t = binding::table();
  const binding::Layout& a = t.at;
  return available() && t.contexts_missing.empty() && t.contexts.fetch && t.contexts.set_current &&
         t.contexts.localize && binding::known(a.widget_data) && binding::known(a.data_contexts) &&
         binding::known(a.data_context_count) && binding::known(a.data_parent_override) && a.data_context_size &&
         binding::known(a.data_context_variant) && binding::known(a.data_context_type) &&
         binding::known(a.data_context_enabled) && binding::known(a.data_container_inline) &&
         a.data_container_capacity > 0 && binding::known(a.widget_parent);
}

// The thread's current contexts put back however the localization ends.
struct Current {
  const binding::Contexts& c;
  const void* previous;
  Current(const binding::Contexts& with, const void* array) : c(with), previous(with.set_current(array)) {}
  ~Current() { c.set_current(previous); }
  Current(const Current&) = delete;
  Current& operator=(const Current&) = delete;
};

std::string evaluate_in_read(void* widget, std::string_view expression) {
  if (!widget || expression.empty() || !contexts_available()) return {};
  const binding::Table& t = binding::table();
  const binding::Layout& a = t.at;
  constexpr int kMaxTypes = 32;
  binding::ContextAndType entries[kMaxTypes] = {};
  int n = 0;
  Locked lock;
  // the types of the enabled contexts up the chain, nearest first (only ints are read: the engine resolves them)
  int depth = 0;
  for (const void* w = widget; w && depth < 512; ++depth) {
    const void* props = at<const void*>(w, a.widget_data);
    const void* next = props ? at<const void*>(props, a.data_parent_override) : nullptr;
    if (props) {
      const unsigned char* list = at<const unsigned char*>(props, a.data_contexts);
      const int count = at<int>(props, a.data_context_count);
      for (int i = 0; list && i < count && count < 64 && n < kMaxTypes; ++i) {
        const unsigned char* e = list + static_cast<size_t>(i) * a.data_context_size;
        const int variant = at<int8_t>(e, a.data_context_variant);   // one signed byte on Windows; the low byte of the Mac's int
        const int type = at<int>(e, a.data_context_type);
        if (at<uint8_t>(e, a.data_context_enabled) != 1 || variant < 0 || variant > 3) continue;
        bool have = false;
        for (int k = 0; k < n; ++k) have = have || entries[k].type == type;
        if (!have) entries[n++] = binding::ContextAndType{nullptr, type, 0, {}};
      }
    }
    w = next ? next : at<const void*>(w, a.widget_parent);
  }
  if (n > 0) t.contexts.fetch(widget, entries, n);
  int kept = 0;   // a type nothing supplied stays null: never handed over
  for (int i = 0; i < n; ++i)
    if (entries[i].object) entries[kept++] = entries[i];
  binding::ContextArray array{entries, kept, kept, nullptr};
  alignas(16) unsigned char container[binding::kDataContainerRoom] = {};
  void* inline_room = container + a.data_container_inline;
  std::memcpy(container, &inline_room, sizeof inline_room);
  const int32_t capacity = a.data_container_capacity;
  std::memcpy(container + 8, &capacity, sizeof capacity);
  const binding::StringView view{expression.data(), static_cast<int32_t>(expression.size()), 0, {}};
  if (kept == 0) return t.contexts.localize(&view, nullptr, 0, container, nullptr);
  Current current(t.contexts, &array);
  return t.contexts.localize(&view, nullptr, 0, container, nullptr);
}
}  // namespace

std::string evaluate_in(void* widget, std::string_view expression) {
  return record::kept("text.evaluate_in", widget, std::string(expression), evaluate_in_read(widget, expression));
}

namespace {
constexpr int kMaxLocks = 16;   // nesting depth; the deepest seen is three
alignas(16) unsigned char g_rooms[kMaxLocks][binding::kGameStateLockRoom];
int g_locks = 0;                // rooms in use, a stack
bool g_open = false;            // a bracket begun and not ended
const void* g_contexts = nullptr;   // the thread's current contexts when it began
}  // namespace

Locked::Locked() {
  if (!available() || g_locks >= kMaxLocks) return;
  slot_ = g_locks++;
  std::memset(g_rooms[slot_], 0, sizeof g_rooms[slot_]);
  binding::table().text.lock(g_rooms[slot_], 1, "ck3access text");
}

Locked::~Locked() {
  if (slot_ < 0) return;
  binding::table().text.unlock(g_rooms[slot_]);
  g_locks = slot_;
}

bool begun() {
  if (g_open) recover();
  const binding::Contexts& c = binding::table().contexts;
  g_contexts = nullptr;
  if (c.set_current) {   // it gives back the one it replaces: put straight back
    g_contexts = c.set_current(nullptr);
    c.set_current(g_contexts);
  }
  g_open = true;
  return g_contexts != nullptr;
}

void ended() { g_open = false; }

std::string recover() {
  if (!g_open) return {};
  g_open = false;
  std::string what;
  const binding::Contexts& c = binding::table().contexts;
  if (c.set_current && c.set_current(g_contexts) != g_contexts) what = "the current data contexts put back";
  if (g_locks > 0) {
    what += std::string(what.empty() ? "" : "; ") + std::to_string(g_locks) + " game-state lock(s) released";
    while (g_locks > 0) binding::table().text.unlock(g_rooms[--g_locks]);
  }
  return what.empty() ? "nothing left behind" : what;
}

}  // namespace ck3::game::text
