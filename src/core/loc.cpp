#include "core/loc.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace ck3::loc {
namespace {

void append_utf8(std::string& out, unsigned cp) {
  if (cp < 0x80) out += static_cast<char>(cp);
  else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
  else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

struct JsonReader {
  std::string_view s;
  std::size_t i = 0;
  std::string error;

  void skip_ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++; }
  bool fail(const std::string& what) {
    if (error.empty()) {
      std::size_t line = 1 + static_cast<std::size_t>(std::count(s.begin(), s.begin() + static_cast<std::ptrdiff_t>(std::min(i, s.size())), '\n'));
      error = what + " at line " + std::to_string(line);
    }
    return false;
  }
  bool hex4(unsigned& out) {
    if (i + 4 > s.size()) return false;
    out = 0;
    for (int k = 0; k < 4; k++) {
      char c = s[i++];
      out <<= 4;
      if (c >= '0' && c <= '9') out |= static_cast<unsigned>(c - '0');
      else if (c >= 'a' && c <= 'f') out |= static_cast<unsigned>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') out |= static_cast<unsigned>(c - 'A' + 10);
      else return false;
    }
    return true;
  }
  bool string(std::string& out) {
    if (i >= s.size() || s[i] != '"') return fail("expected a string");
    i++;
    out.clear();
    while (i < s.size()) {
      char c = s[i++];
      if (c == '"') return true;
      if (c != '\\') { out += c; continue; }
      if (i >= s.size()) break;
      char e = s[i++];
      switch (e) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'u': {
          unsigned cp = 0;
          if (!hex4(cp)) return fail("bad \\u escape");
          if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u') {
            i += 2;
            unsigned low = 0;
            if (!hex4(low) || low < 0xDC00 || low > 0xDFFF) return fail("bad surrogate pair");
            cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
          }
          append_utf8(out, cp);
          break;
        }
        default: return fail("unknown escape");
      }
    }
    return fail("unterminated string");
  }
};

bool is_name_char(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// One {name} or {name|form|form} at text[open]; on success sets `close` to the index of its '}'.
bool parse_placeholder(std::string_view text, std::size_t open, std::size_t& close, std::string_view& name,
                       std::vector<std::string_view>& forms) {
  std::size_t j = open + 1;
  while (j < text.size() && is_name_char(text[j])) j++;
  if (j == open + 1 || j >= text.size()) return false;
  name = text.substr(open + 1, j - open - 1);
  forms.clear();
  if (text[j] == '}') { close = j; return true; }
  if (text[j] != '|') return false;
  std::size_t end = text.find('}', j);
  if (end == std::string_view::npos) return false;
  std::size_t start = j + 1;
  for (std::size_t k = start; k <= end; k++) {
    if (k == end || text[k] == '|') { forms.push_back(text.substr(start, k - start)); start = k + 1; }
  }
  close = end;
  return true;
}

bool parse_number(std::string_view text, double& out) {
  std::string s(text);
  if (s.empty()) return false;
  char* end = nullptr;
  out = std::strtod(s.c_str(), &end);
  return end != s.c_str() && *end == '\0';
}

bool known_language(std::string_view language) {
  for (std::string_view l : kLanguages) if (l == language) return true;
  return false;
}

}  // namespace

bool parse_flat_json(std::string_view json, Table& out, std::string& error) {
  JsonReader r{json, 0, {}};
  if (json.size() >= 3 && static_cast<unsigned char>(json[0]) == 0xEF && static_cast<unsigned char>(json[1]) == 0xBB &&
      static_cast<unsigned char>(json[2]) == 0xBF) r.i = 3;  // a byte-order mark
  auto done = [&](bool ok) { if (!ok) error = r.error; return ok; };
  r.skip_ws();
  if (r.i >= json.size() || json[r.i] != '{') return done(r.fail("expected an object"));
  r.i++;
  r.skip_ws();
  if (r.i < json.size() && json[r.i] == '}') { r.i++; }
  else {
    for (;;) {
      std::string key, value;
      r.skip_ws();
      if (!r.string(key)) return done(false);
      r.skip_ws();
      if (r.i >= json.size() || json[r.i] != ':') return done(r.fail("expected ':'"));
      r.i++;
      r.skip_ws();
      if (!r.string(value)) return done(r.fail("value of \"" + key + "\" is not a string"));
      if (!out.emplace(key, std::move(value)).second) return done(r.fail("duplicate key \"" + key + "\""));
      r.skip_ws();
      if (r.i < json.size() && json[r.i] == ',') { r.i++; continue; }
      if (r.i < json.size() && json[r.i] == '}') { r.i++; break; }
      return done(r.fail("expected ',' or '}'"));
    }
  }
  r.skip_ws();
  if (r.i != json.size()) return done(r.fail("text after the object"));
  return true;
}

int plural_form_count(std::string_view language) {
  if (language == "polish" || language == "russian") return 3;
  if (language == "simp_chinese" || language == "korean" || language == "japanese") return 1;
  return 2;
}

int plural_form(std::string_view language, double n) {
  const int count = plural_form_count(language);
  if (count == 1) return 0;
  n = std::fabs(n);
  if (n != std::floor(n)) return count - 1;
  const long long i = static_cast<long long>(n);
  if (language == "french") return i <= 1 ? 0 : 1;
  if (language == "polish") {
    if (i == 1) return 0;
    const long long d = i % 10, h = i % 100;
    return (d >= 2 && d <= 4 && !(h >= 12 && h <= 14)) ? 1 : 2;
  }
  if (language == "russian") {
    const long long d = i % 10, h = i % 100;
    if (d == 1 && h != 11) return 0;
    return (d >= 2 && d <= 4 && !(h >= 12 && h <= 14)) ? 1 : 2;
  }
  return i == 1 ? 0 : 1;
}

std::vector<std::string> placeholders(std::string_view text) {
  std::vector<std::string> names;
  for (std::size_t i = 0; i < text.size(); i++) {
    if (text[i] != '{') continue;
    std::size_t close;
    std::string_view name;
    std::vector<std::string_view> forms;
    if (!parse_placeholder(text, i, close, name, forms)) continue;
    if (std::find(names.begin(), names.end(), name) == names.end()) names.emplace_back(name);
    i = close;
  }
  return names;
}

void Localizer::set_root(std::filesystem::path root) {
  root_ = std::move(root);
  load_language(kFallbackLanguage, fallback_);
  if (language_ != kFallbackLanguage) load_language(language_, current_);
  refresh_punctuation();
}

bool Localizer::set_language(std::string_view language) {
  std::string wanted(known_language(language) ? language : kFallbackLanguage);
  if (!known_language(language) && log) log("unknown language \"" + std::string(language) + "\", using english");
  if (wanted == language_) return false;
  language_ = std::move(wanted);
  current_.clear();
  if (language_ != kFallbackLanguage) load_language(language_, current_);
  refresh_punctuation();
  reported_missing_.clear();
  return true;
}

void Localizer::add_table(std::string_view language, std::string_view table, Table entries) {
  if (language == kFallbackLanguage) fallback_[std::string(table)] = std::move(entries);
  else if (language == language_) current_[std::string(table)] = std::move(entries);
  else return;
  if (table == "punctuation") refresh_punctuation();
}

void Localizer::load_language(std::string_view language, Tables& into) {
  if (root_.empty()) return;
  const std::filesystem::path dir = root_ / std::string(language);
  std::error_code ec;
  if (!std::filesystem::is_directory(dir, ec)) {
    if (log) log("no locale folder " + dir.string());
    return;
  }
  for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
    if (entry.path().extension() != ".json") continue;
    std::ifstream in(entry.path(), std::ios::binary);
    std::stringstream buffer;
    buffer << in.rdbuf();
    Table table;
    std::string error;
    if (!in || !parse_flat_json(buffer.str(), table, error)) {
      if (log) log("locale file " + entry.path().string() + ": " + (error.empty() ? "cannot read" : error));
      continue;
    }
    into[entry.path().stem().string()] = std::move(table);
  }
}

void Localizer::refresh_punctuation() {
  punctuation_ = Punctuation{};
  auto read = [this](std::string_view key, std::string& into) {
    if (const std::string* v = find("punctuation", key)) into = *v;
  };
  read("list", punctuation_.list);
  read("words", punctuation_.words);
  read("sentence", punctuation_.sentence);
}

const std::string* Localizer::find(std::string_view table, std::string_view key) const {
  for (const Tables* tables : {&current_, &fallback_}) {
    auto t = tables->find(std::string(table));
    if (t == tables->end()) continue;
    auto v = t->second.find(std::string(key));
    if (v != t->second.end()) return &v->second;
  }
  return nullptr;
}

bool Localizer::has(std::string_view table, std::string_view key) const { return find(table, key) != nullptr; }

std::string Localizer::get(std::string_view table, std::string_view key) const {
  if (const std::string* v = find(table, key)) return *v;
  std::string id = std::string(table) + "." + std::string(key);
  if (log && reported_missing_.emplace(id, true).second) log("missing string: " + id);
  return std::string(key);
}

std::string Localizer::substitute(std::string_view text, const std::vector<std::pair<std::string, std::string>>& vars) const {
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size(); i++) {
    std::size_t close;
    std::string_view name;
    std::vector<std::string_view> forms;
    if (text[i] != '{' || !parse_placeholder(text, i, close, name, forms)) { out += text[i]; continue; }
    auto var = std::find_if(vars.begin(), vars.end(), [&](const auto& v) { return v.first == name; });
    if (var == vars.end()) { out.append(text.substr(i, close - i + 1)); i = close; continue; }  // left visible: a bug to see
    if (forms.empty()) out += var->second;
    else {
      double n = 0;
      std::size_t form = forms.size() - 1;
      if (parse_number(var->second, n)) form = std::min<std::size_t>(static_cast<std::size_t>(plural_form(language_, n)), forms.size() - 1);
      out.append(forms[form]);
    }
    i = close;
  }
  return out;
}

std::string Localizer::format(std::string_view table, std::string_view key,
                              const std::vector<std::pair<std::string, std::string>>& vars) const {
  return substitute(get(table, key), vars);
}

Localizer& current() {
  static Localizer instance;
  return instance;
}

Message Message::raw(std::string text) {
  Message m;
  m.text_ = std::move(text);
  return m;
}

Message Message::number(long long n) { return raw(std::to_string(n)); }

Message Message::localized(std::string table, std::string key, std::vector<std::pair<std::string, Message>> vars) {
  Message m;
  m.kind_ = Kind::Localized;
  m.table_ = std::move(table);
  m.text_ = std::move(key);
  m.vars_ = std::move(vars);
  return m;
}

Message Message::join(Join how, std::vector<Message> parts) {
  Message m;
  m.kind_ = Kind::Joined;
  m.join_ = how;
  for (Message& p : parts)
    if (!p.empty()) m.parts_.push_back(std::move(p));
  return m;
}

bool Message::empty() const {
  switch (kind_) {
    case Kind::Raw: return text_.empty();
    case Kind::Localized: return false;
    case Kind::Joined: return parts_.empty();
  }
  return true;
}

std::string Message::resolve(const Localizer& l) const {
  switch (kind_) {
    case Kind::Raw: return text_;
    case Kind::Localized: {
      std::vector<std::pair<std::string, std::string>> vars;
      vars.reserve(vars_.size());
      for (const auto& [name, value] : vars_) vars.emplace_back(name, value.resolve(l));
      return l.format(table_, text_, vars);
    }
    case Kind::Joined: {
      const Punctuation& p = l.punctuation();
      const std::string& sep = join_ == Join::List ? p.list : join_ == Join::Sentence ? p.sentence : p.words;
      std::string out;
      for (const Message& part : parts_) {
        std::string r = part.resolve(l);
        if (r.empty()) continue;
        if (!out.empty()) out += sep;
        out += r;
      }
      return out;
    }
  }
  return {};
}

std::string text(std::string_view key) { return current().get("ui", key); }
std::string text(std::string_view key, const std::vector<std::pair<std::string, std::string>>& vars) {
  return current().format("ui", key, vars);
}

}  // namespace ck3::loc
