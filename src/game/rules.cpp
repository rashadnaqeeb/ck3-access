// rules.h: the Game Rules window's own data, through the game binding (game/binding.h; probes/rules.cpp was the
// research). No offset and no symbol spelling lives here.
#include "game/rules.h"
#include "game/record.h"

#include <chrono>
#include <cstring>
#include <unordered_map>

#include "game/binding.h"
#include "host.h"

namespace ck3::game::rules {
namespace {

using binding::StringView;

const Services* g_sv = nullptr;
bool g_ready = false;
const binding::Layout& at = binding::table().at;
const binding::Rules& fn = binding::table().rules;

template <class T>
bool read(const void* base, size_t offset, T* out) {
  return base && g_sv->read(static_cast<const char*>(base) + offset, out, sizeof(T));
}

struct Array { const void* data = nullptr; int count = 0; };
Array array_at(const void* a) {
  Array out;
  if (!read(a, 0, &out.data) || !read(a, at.array_count, &out.count)) return {};
  if (!out.data || out.count < 0 || out.count > 100000) return {};
  return out;
}
const void* pointer_at(const Array& a, int i) {
  const void* p = nullptr;
  return read(a.data, static_cast<size_t>(i) * sizeof(void*), &p) ? p : nullptr;
}

// What the game says about a rule or a setting never changes while it runs, short of a change of language, but
// asking is not free: CGameRule::GetName runs the text through the game's formatter, and every read here is a
// guarded one. A screen asks on every render, so the answers are kept for two seconds.
struct RuleInfo { std::string key, name; std::vector<const void*> settings; };
struct SettingInfo { std::string name, description; bool blocks_achievements = false; };
std::unordered_map<const void*, RuleInfo> g_rule_info;
std::unordered_map<const void*, SettingInfo> g_setting_info;
std::chrono::steady_clock::time_point g_info_from;
int g_blocks_token = 0;
bool g_blocks_token_known = false;

void expire_info() {
  const auto now = std::chrono::steady_clock::now();
  if (now - g_info_from <= std::chrono::seconds(2)) return;
  g_rule_info.clear();
  g_setting_info.clear();
  g_info_from = now;
}

bool blocks_achievements(const void* setting) {
  if (!g_blocks_token_known) {
    static constexpr char kFlag[] = "blocks_achievements";   // game/common/game_rules/_game_rules.info
    const StringView view{kFlag, static_cast<int32_t>(sizeof kFlag - 1), 0, {0, 0, 0}};
    g_blocks_token = fn.find_token(&view);
    g_blocks_token_known = true;
  }
  // FindTok answers 12 for a word the lexer does not know (read whole and seen live: 22398 for the flag, 12 for a
  // made-up word). A game that drops the flag must not make every setting with an unknown flag "block".
  if (g_blocks_token == at.unknown_token) return false;
  const Array flags = array_at(static_cast<const char*>(setting) + at.setting_flags);
  for (int i = 0; i < flags.count; i++) {
    int token = 0;
    if (read(flags.data, static_cast<size_t>(i) * sizeof(int), &token) && token == g_blocks_token) return true;
  }
  return false;
}

const RuleInfo& rule_info(const void* rule) {
  auto it = g_rule_info.find(rule);
  if (it != g_rule_info.end()) return it->second;
  RuleInfo info;
  info.key = binding::guarded_string(static_cast<const char*>(rule) + at.rule_key);
  info.name = fn.rule_name(rule);
  const Array settings = array_at(static_cast<const char*>(rule) + at.rule_settings);
  for (int i = 0; i < settings.count && i < 1000; i++) info.settings.push_back(pointer_at(settings, i));
  return g_rule_info.emplace(rule, std::move(info)).first->second;
}

const SettingInfo& setting_info(const void* setting) {
  auto it = g_setting_info.find(setting);
  if (it != g_setting_info.end()) return it->second;
  SettingInfo info{fn.setting_name(setting), fn.setting_description(setting), blocks_achievements(setting)};
  return g_setting_info.emplace(setting, std::move(info)).first->second;
}

// One entry of the window's list: the pair the window keeps for a rule (the rule and its chosen setting).
struct Entry { void* pair = nullptr; const void* rule = nullptr; const void* setting = nullptr; };
std::vector<Entry> entries() {
  std::vector<Entry> out;
  if (!g_ready) return out;
  expire_info();
  void* app = fn.interface();
  void* gui = app ? fn.rules_gui(app) : nullptr;
  if (!gui) return out;
  const Array list = array_at(fn.visible(gui));   // CPdxArray<CGuiGameRule*>
  for (int i = 0; i < list.count; i++) {
    Entry e;
    e.pair = const_cast<void*>(pointer_at(list, i));
    if (!read(e.pair, at.pair_rule, &e.rule) || !read(e.pair, at.pair_setting, &e.setting)) continue;
    if (e.rule && e.setting) out.push_back(e);
  }
  return out;
}

}  // namespace

bool init(const Services* sv, std::string* error) {
  g_sv = sv;
  g_ready = false;
  g_rule_info.clear();
  g_setting_info.clear();
  g_blocks_token_known = false;
  const std::string& missing = binding::table().rules_missing;
  if (!missing.empty()) {
    if (error) *error = "names not found in the game: " + missing;
    return false;
  }
  g_ready = true;
  return true;
}

bool ready() { return g_ready; }

static std::vector<Rule> visible_read() {
  std::vector<Rule> out;
  for (const Entry& e : entries()) {
    const RuleInfo& rule = rule_info(e.rule);
    if (rule.key.empty()) continue;
    const SettingInfo& chosen = setting_info(e.setting);
    Rule r;
    r.key = rule.key;
    r.name = rule.name;
    r.setting = chosen.name;
    r.description = chosen.description;
    r.options = static_cast<int>(rule.settings.size());
    for (std::size_t i = 0; i < rule.settings.size(); i++)
      if (rule.settings[i] == e.setting) r.chosen = static_cast<int>(i);
    r.blocks_achievements = chosen.blocks_achievements;
    out.push_back(std::move(r));
  }
  return out;
}

std::vector<Rule> visible() {
  return record::kept("rules.visible", nullptr, "", visible_read());
}

static std::vector<Option> options_read(const std::string& key) {
  std::vector<Option> out;
  for (const Entry& e : entries()) {
    const RuleInfo& rule = rule_info(e.rule);
    if (rule.key != key) continue;
    for (const void* setting : rule.settings) {
      if (!setting) { out.push_back({}); continue; }   // keep the indexes the arrows use
      const SettingInfo& info = setting_info(setting);
      out.push_back({info.name, info.description, info.blocks_achievements});
    }
    break;
  }
  return out;
}

std::vector<Option> options(const std::string& key) {
  return record::kept("rules.options", nullptr, key, options_read(key));
}

void choose(const std::string& key, int index) {
  for (const Entry& e : entries()) {
    const RuleInfo& rule = rule_info(e.rule);
    if (rule.key != key) continue;
    if (index < 0 || static_cast<std::size_t>(index) >= rule.settings.size()) return;
    const void* wanted = rule.settings[static_cast<std::size_t>(index)];
    // Next() moves the choice one along and wraps: at most one lap.
    for (std::size_t presses = 0; presses < rule.settings.size(); presses++) {
      const void* now = nullptr;
      if (!read(e.pair, at.pair_setting, &now) || now == wanted) return;
      fn.next(e.pair);
    }
    return;
  }
}

}  // namespace ck3::game::rules
