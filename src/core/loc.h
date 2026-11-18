#pragma once
// The mod's own words, in the player's language. Modelled on wotr-access (src/Message.cs,
// src/Localization/LocalizationManager.cs) and Hades 2 Access (docs/translating.md): flat JSON per language and
// table, English as the complete manifest and the fallback, {name} placeholders, {name|form|form} plurals, and
// per-language joining rules. Engine-free: the host says which language the game is in.
//
// RULE: every string the mod speaks comes from here. No English literal in a speech path; debug output is the only
// exception. Game text (names, descriptions, labels) is already in the player's language and passes through.
//
// Files: <root>/<language>/<table>.json, each a flat object {"key": "text with {placeholders}"}. <language> is the
// game's own name for it: english french german spanish polish russian simp_chinese korean japanese. The table
// "punctuation" holds the joining rules (list, words, sentence).
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ck3::loc {

inline constexpr std::string_view kFallbackLanguage = "english";
// Every language the game ships, by the game's own name (its localization folders and `l_<name>` file headers).
inline constexpr std::string_view kLanguages[] = {"english", "french",       "german", "spanish", "polish",
                                                  "russian", "simp_chinese", "korean", "japanese"};

// How a language joins pieces of speech. Each value includes its own spaces.
struct Punctuation {
  std::string list = ", ";      // between facts read one after another: "Settings, button, 2 of 7"
  std::string words = " ";      // between words the mod joins; "" for Chinese and Japanese
  std::string sentence = ". ";  // between lines that carry no punctuation of their own
};

using Table = std::unordered_map<std::string, std::string>;

// Parses a flat JSON object of string values. Returns false and fills `error` on anything else (a nested value, a
// duplicate key, bad syntax): a locale file that is not what the format says must fail loudly, not half-load.
bool parse_flat_json(std::string_view json, Table& out, std::string& error);

// The plural form index for `n` in `language`, counting from 0 in the order the forms are written:
// english, german, spanish: one, other. french: one (0 and 1), other. polish, russian: one, few, many.
// simp_chinese, korean, japanese: a single form. A non-integer takes the last form.
int plural_form(std::string_view language, double n);
// How many forms `language` writes.
int plural_form_count(std::string_view language);

// The placeholder names a template uses, in order of first appearance; a plural placeholder reports its name once.
std::vector<std::string> placeholders(std::string_view text);

class Localizer {
 public:
  // Where the locale folders live. Loads English at once; the current language stays as it was.
  void set_root(std::filesystem::path root);
  // Switches language, loading its tables. Unknown names fall back to English. Returns true when it changed.
  bool set_language(std::string_view language);
  const std::string& language() const { return language_; }

  // Tables added from memory (tests, and strings compiled in as the last resort when no file can be read).
  void add_table(std::string_view language, std::string_view table, Table entries);

  // The text for table.key in the current language, else English, else the key itself (and on_missing fires once
  // per key: a missing string is a mod bug the log must show).
  std::string get(std::string_view table, std::string_view key) const;
  bool has(std::string_view table, std::string_view key) const;
  const Punctuation& punctuation() const { return punctuation_; }

  // get() + substitution. vars: placeholder name -> already-resolved text. A plural reads its number from the
  // variable's text.
  std::string format(std::string_view table, std::string_view key,
                     const std::vector<std::pair<std::string, std::string>>& vars) const;
  // Substitution alone, on a template the caller already has.
  std::string substitute(std::string_view text, const std::vector<std::pair<std::string, std::string>>& vars) const;

  std::function<void(std::string_view message)> log;  // load problems and missing keys; unset = silent

 private:
  using Tables = std::unordered_map<std::string, Table>;
  void load_language(std::string_view language, Tables& into);
  void refresh_punctuation();
  const std::string* find(std::string_view table, std::string_view key) const;
  std::filesystem::path root_;
  std::string language_{kFallbackLanguage};
  Tables current_, fallback_;
  Punctuation punctuation_;
  mutable std::unordered_map<std::string, bool> reported_missing_;
};

// The process-wide localizer (speech has one output, so it has one language).
Localizer& current();

// A speech value that resolves late: raw text, or a locale key with variables, or several of those joined. Build it
// anywhere, hand it around, and resolve it at the moment of speaking, so a language switch applies to everything not
// yet spoken. wotr-access's Message.
class Message {
 public:
  enum class Join { Words, List, Sentence };

  Message() = default;  // empty
  static Message raw(std::string text);
  static Message number(long long n);
  static Message localized(std::string table, std::string key, std::vector<std::pair<std::string, Message>> vars = {});
  // Joins the non-empty parts with the language's separator of that kind.
  static Message join(Join how, std::vector<Message> parts);

  // Known-empty without resolving (a localized message is never known-empty).
  bool empty() const;
  std::string resolve() const { return resolve(current()); }
  std::string resolve(const Localizer& l) const;

 private:
  enum class Kind { Raw, Localized, Joined };
  Kind kind_ = Kind::Raw;
  std::string text_, table_;  // Raw: text_. Localized: table_ and the key in text_.
  std::vector<std::pair<std::string, Message>> vars_;
  std::vector<Message> parts_;
  Join join_ = Join::Words;
};

// Shorthand for the "ui" table, resolved now: loc::text("nav.no_tooltip"), loc::text("nav.position",
// {{"index", "2"}, {"count", "7"}}). Use a Message instead when the text is stored rather than spoken at once.
std::string text(std::string_view key);
std::string text(std::string_view key, const std::vector<std::pair<std::string, std::string>>& vars);

}  // namespace ck3::loc
