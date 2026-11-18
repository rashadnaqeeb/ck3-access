#include <doctest/doctest.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include "core/loc.h"
#include "core/typeahead.h"

using namespace ck3::loc;

TEST_CASE("flat JSON: strings, escapes, and loud failure on anything else") {
  Table t;
  std::string err;
  CHECK(parse_flat_json("{ \"a\": \"x\", \"b.c\": \"line\\nnext \\\"q\\\" \\u00e9 \\ud83d\\ude00\" }", t, err));
  CHECK(t["a"] == "x");
  CHECK(t["b.c"] == "line\nnext \"q\" \xC3\xA9 \xF0\x9F\x98\x80");
  Table e;
  CHECK(parse_flat_json("\xEF\xBB\xBF{}", e, err));
  CHECK(e.empty());
  for (const char* bad : {"", "[]", "{\"a\": 1}", "{\"a\": {\"b\": \"c\"}}", "{\"a\": \"x\",}", "{\"a\": \"x\" \"b\": \"y\"}",
                          "{\"a\": \"x\", \"a\": \"y\"}", "{\"a\": \"x\"} trailing", "{\"a\": \"unterminated}"}) {
    Table b;
    std::string why;
    CHECK_FALSE(parse_flat_json(bad, b, why));
    CHECK_FALSE(why.empty());
  }
}

TEST_CASE("plural forms follow each language's rule") {
  CHECK(plural_form("english", 1) == 0);
  CHECK(plural_form("english", 0) == 1);
  CHECK(plural_form("english", 2) == 1);
  CHECK(plural_form("german", 1) == 0);
  CHECK(plural_form("spanish", 5) == 1);
  CHECK(plural_form("french", 0) == 0);
  CHECK(plural_form("french", 1) == 0);
  CHECK(plural_form("french", 2) == 1);
  for (auto [n, form] : {std::pair{1, 0}, {2, 1}, {4, 1}, {5, 2}, {11, 2}, {12, 2}, {14, 2}, {21, 0}, {22, 1}, {25, 2}, {101, 0}, {111, 2}, {112, 2}, {0, 2}})
    CHECK_MESSAGE(plural_form("russian", n) == form, "russian ", n);
  for (auto [n, form] : {std::pair{1, 0}, {2, 1}, {4, 1}, {5, 2}, {12, 2}, {21, 2}, {22, 1}, {25, 2}, {101, 2}, {112, 2}, {0, 2}})
    CHECK_MESSAGE(plural_form("polish", n) == form, "polish ", n);
  for (const char* one : {"simp_chinese", "korean", "japanese"}) {
    CHECK(plural_form_count(one) == 1);
    CHECK(plural_form(one, 7) == 0);
  }
  CHECK(plural_form("english", 1.5) == 1);
  CHECK(plural_form("russian", 1.5) == 2);
}

TEST_CASE("substitution: placeholders, plurals, and an unknown placeholder left visible") {
  Localizer l;
  l.add_table("english", "ui", {{"pos", "{index} of {count}"}, {"heirs", "{count} {count|heir|heirs}"}, {"bare", "plain"}});
  CHECK(l.format("ui", "pos", {{"index", "2"}, {"count", "7"}}) == "2 of 7");
  CHECK(l.format("ui", "heirs", {{"count", "1"}}) == "1 heir");
  CHECK(l.format("ui", "heirs", {{"count", "3"}}) == "3 heirs");
  CHECK(l.format("ui", "pos", {{"index", "2"}}) == "2 of {count}");
  CHECK(l.substitute("{a}{b} {not closed", {{"a", "x"}, {"b", "y"}}) == "xy {not closed");
  CHECK(l.substitute("{n|one|few|many}", {{"n", "not a number"}}) == "many");
  CHECK(placeholders("{count} {count|heir|heirs} of {name}") == std::vector<std::string>{"count", "name"});
}

TEST_CASE("the current language wins, English fills gaps, a missing key is reported once and reads as the key") {
  Localizer l;
  std::vector<std::string> log;
  l.log = [&](std::string_view m) { log.emplace_back(m); };
  l.add_table("english", "ui", {{"a", "English a"}, {"b", "English b"}, {"heirs", "{count|heir|heirs}"}});
  CHECK(l.set_language("russian"));
  CHECK_FALSE(l.set_language("russian"));
  l.add_table("russian", "ui", {{"a", "Russian a"}, {"heirs", "{count|one|few|many}"}});
  CHECK(l.get("ui", "a") == "Russian a");
  CHECK(l.get("ui", "b") == "English b");
  CHECK(l.format("ui", "heirs", {{"count", "3"}}) == "few");
  CHECK(l.format("ui", "heirs", {{"count", "5"}}) == "many");
  log.clear();
  CHECK(l.get("ui", "nope") == "nope");
  CHECK(l.get("ui", "nope") == "nope");
  CHECK(log.size() == 1);
  CHECK(l.set_language("klingon") == true);   // unknown: back to English
  CHECK(l.language() == "english");
  CHECK(l.get("ui", "a") == "English a");
}

TEST_CASE("a Message resolves late, in whatever language is current when it is spoken") {
  Localizer l;
  l.add_table("english", "ui", {{"pos", "{index} of {count}"}, {"role.button", "button"}});
  Message m = Message::join(Message::Join::List,
                            {Message::raw("Settings"), Message::localized("ui", "role.button"), Message(),
                             Message::localized("ui", "pos", {{"index", Message::number(2)}, {"count", Message::number(7)}})});
  CHECK(m.resolve(l) == "Settings, button, 2 of 7");
  l.set_language("german");
  l.add_table("german", "ui", {{"pos", "{index} von {count}"}, {"role.button", "Schalter"}});
  CHECK(m.resolve(l) == "Settings, Schalter, 2 von 7");
  CHECK(Message().empty());
  CHECK(Message::join(Message::Join::Words, {Message(), Message::raw("")}).empty());
  CHECK_FALSE(Message::localized("ui", "pos").empty());
}

TEST_CASE("type-ahead text folding covers the scripts CK3 ships") {
  using namespace ck3::core::text_util;
  CHECK(to_lower_invariant("\xD0\x9C\xD0\x9E\xD0\xA1\xD0\x9A\xD0\x92\xD0\x90") == "\xD0\xBC\xD0\xBE\xD1\x81\xD0\xBA\xD0\xB2\xD0\xB0");   // MOSKVA
  CHECK(remove_diacritics("\xD1\x91\xD0\xB9") == "\xD0\xB5\xD0\xB8");            // io, short i -> ie, i
  CHECK(remove_diacritics(to_lower_invariant("\xC5\x81\xC3\xB3\x64\xC5\xBA")) == "\xC5\x82odz");   // Polish: accents fold, l with stroke stays
  CHECK(to_lower_invariant("\xC3\x89\x43OLE") == "\xC3\xA9\x63ole");
  CHECK(is_letter('a'));
  CHECK_FALSE(is_letter('7'));
  CHECK_FALSE(is_letter(' '));
  CHECK(is_letter(0x416));    // Cyrillic
  CHECK(is_letter(0x4E2D));   // Han
  CHECK(is_letter(0x3042));   // Hiragana
  CHECK(is_letter(0xD55C));   // Hangul
  CHECK_FALSE(is_letter(0x3002));  // ideographic full stop
}

// The shipped locale files themselves: English is the manifest, every other language may only hold English's keys,
// with English's placeholders and the right number of plural forms. (tools/locale_status.py reports the same and
// also lists what each language still lacks.)
TEST_CASE("the repo's locale files are well formed") {
  namespace fs = std::filesystem;
  const fs::path root = fs::path(CK3ACCESS_SOURCE_DIR) / "locale";
  auto load = [&](const fs::path& file, Table& t) {
    std::ifstream in(file, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    std::string err;
    bool ok = parse_flat_json(ss.str(), t, err);
    CHECK_MESSAGE(ok, file.string(), ": ", err);
    return ok;
  };
  REQUIRE(fs::is_directory(root / "english"));
  for (const auto& dir : fs::directory_iterator(root)) {
    if (!dir.is_directory()) continue;
    const std::string language = dir.path().filename().string();
    CHECK_MESSAGE(std::find(std::begin(kLanguages), std::end(kLanguages), language) != std::end(kLanguages), language, " is not a game language");
    for (const auto& file : fs::directory_iterator(dir.path())) {
      if (file.path().extension() != ".json") continue;
      Table table, english;
      if (!load(file.path(), table)) continue;
      const fs::path english_file = root / "english" / file.path().filename();
      REQUIRE_MESSAGE(fs::exists(english_file), file.path().string(), " has no English file");
      load(english_file, english);
      for (const auto& [key, value] : table) {
        auto en = english.find(key);
        REQUIRE_MESSAGE(en != english.end(), language, "/", file.path().filename().string(), ": key ", key, " is not in English");
        auto a = placeholders(value), b = placeholders(en->second);
        CHECK_MESSAGE(std::set<std::string>(a.begin(), a.end()) == std::set<std::string>(b.begin(), b.end()), language, " ", key, ": placeholders differ from English");
        for (std::size_t i = value.find('|'); i != std::string::npos; i = value.find('|', value.find('}', i))) {
          const std::size_t open = value.rfind('{', i), close = value.find('}', i);
          REQUIRE(open != std::string::npos);
          REQUIRE(close != std::string::npos);
          const auto forms = std::count(value.begin() + static_cast<std::ptrdiff_t>(open), value.begin() + static_cast<std::ptrdiff_t>(close), '|');
          CHECK_MESSAGE(forms == plural_form_count(language), language, " ", key, ": wrong number of plural forms");
        }
      }
    }
  }
}
