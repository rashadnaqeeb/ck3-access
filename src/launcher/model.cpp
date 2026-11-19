#include "launcher/model.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "core/typeahead.h"

namespace ck3::launcher {

// ---- paths ----

fs::path path_from_utf8(std::string_view utf8) {
  return fs::path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
}
std::string path_to_utf8(const fs::path& p) {
  const std::u8string u = p.u8string();
  return std::string(u.begin(), u.end());
}
std::string path_to_generic_utf8(const fs::path& p) {
  const std::u8string u = p.generic_u8string();
  return std::string(u.begin(), u.end());
}

bool read_file(const fs::path& p, std::string& out) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  std::ostringstream s;
  s << f.rdbuf();
  if (f.bad()) return false;
  out = std::move(s).str();
  return true;
}

bool write_file_atomic(const fs::path& p, std::string_view content, std::string& error) {
  std::error_code ec;
  if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
  fs::path tmp = p;
  tmp += ".ck3access-tmp";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) {
      error = path_to_utf8(tmp);
      return false;
    }
    f.write(content.data(), static_cast<std::streamsize>(content.size()));
    f.close();
    if (!f) {
      error = path_to_utf8(tmp);
      fs::remove(tmp, ec);
      return false;
    }
  }
  fs::rename(tmp, p, ec);  // replaces an existing file on both platforms
  if (ec) {
    error = path_to_utf8(p) + ": " + ec.message();
    fs::remove(tmp, ec);
    return false;
  }
  return true;
}

// ---- JSON ----

Json Json::make_string(std::string s) {
  Json j;
  j.type = Type::String;
  j.string = std::move(s);
  return j;
}
Json Json::make_array() {
  Json j;
  j.type = Type::Array;
  return j;
}
Json Json::make_object() {
  Json j;
  j.type = Type::Object;
  return j;
}
const Json* Json::get(std::string_view key) const {
  if (type != Type::Object) return nullptr;
  for (const auto& [k, v] : object)
    if (k == key) return &v;
  return nullptr;
}
std::string Json::get_string(std::string_view key, std::string fallback) const {
  const Json* v = get(key);
  return v && v->type == Type::String ? v->string : fallback;
}
void Json::set(std::string key, Json value) {
  type = Type::Object;
  for (auto& [k, v] : object)
    if (k == key) {
      v = std::move(value);
      return;
    }
  object.emplace_back(std::move(key), std::move(value));
}

namespace {

void append_utf8(std::string& out, std::uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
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

struct JsonParser {
  std::string_view s;
  std::size_t i = 0;
  std::string error;
  int depth = 0;

  bool fail(const char* what) {
    if (error.empty()) error = std::string(what) + " at byte " + std::to_string(i);
    return false;
  }
  void ws() {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++;
  }
  bool literal(std::string_view word) {
    if (s.substr(i, word.size()) != word) return false;
    i += word.size();
    return true;
  }
  bool hex4(std::uint32_t& out) {
    if (i + 4 > s.size()) return fail("short \\u escape");
    out = 0;
    for (int k = 0; k < 4; k++) {
      const char c = s[i++];
      out <<= 4;
      if (c >= '0' && c <= '9') out |= static_cast<std::uint32_t>(c - '0');
      else if (c >= 'a' && c <= 'f') out |= static_cast<std::uint32_t>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') out |= static_cast<std::uint32_t>(c - 'A' + 10);
      else return fail("bad \\u escape");
    }
    return true;
  }
  bool string(std::string& out) {
    if (i >= s.size() || s[i] != '"') return fail("expected a string");
    i++;
    out.clear();
    while (true) {
      if (i >= s.size()) return fail("unterminated string");
      const char c = s[i++];
      if (c == '"') return true;
      if (static_cast<unsigned char>(c) < 0x20) return fail("control character in a string");
      if (c != '\\') {
        out += c;
        continue;
      }
      if (i >= s.size()) return fail("unterminated escape");
      const char e = s[i++];
      switch (e) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          std::uint32_t cp;
          if (!hex4(cp)) return false;
          if (cp >= 0xD800 && cp < 0xDC00) {
            std::uint32_t lo;
            if (!literal("\\u") || !hex4(lo) || lo < 0xDC00 || lo > 0xDFFF) return fail("unpaired surrogate");
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
          } else if (cp >= 0xDC00 && cp < 0xE000) {
            return fail("unpaired surrogate");
          }
          append_utf8(out, cp);
          break;
        }
        default: return fail("bad escape");
      }
    }
  }
  bool number(double& out) {
    bool negative = false;
    if (i < s.size() && s[i] == '-') {
      negative = true;
      i++;
    }
    if (i >= s.size() || s[i] < '0' || s[i] > '9') return fail("bad number");
    double v = 0;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') v = v * 10 + (s[i++] - '0');
    if (i < s.size() && s[i] == '.') {
      i++;
      double scale = 0.1;
      if (i >= s.size() || s[i] < '0' || s[i] > '9') return fail("bad number");
      while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
        v += (s[i++] - '0') * scale;
        scale /= 10;
      }
    }
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
      i++;
      bool eneg = false;
      if (i < s.size() && (s[i] == '+' || s[i] == '-')) eneg = s[i++] == '-';
      if (i >= s.size() || s[i] < '0' || s[i] > '9') return fail("bad number");
      int e = 0;
      while (i < s.size() && s[i] >= '0' && s[i] <= '9') e = std::min(e * 10 + (s[i++] - '0'), 400);
      v *= std::pow(10.0, eneg ? -e : e);
    }
    out = negative ? -v : v;
    return true;
  }
  bool value(Json& out) {
    if (++depth > 64) return fail("nested too deeply");
    ws();
    if (i >= s.size()) return fail("expected a value");
    bool ok = true;
    const char c = s[i];
    if (c == '{') {
      out = Json::make_object();
      i++;
      ws();
      if (i < s.size() && s[i] == '}') {
        i++;
      } else {
        while (true) {
          ws();
          std::string key;
          if (!string(key)) return false;
          ws();
          if (i >= s.size() || s[i] != ':') return fail("expected ':'");
          i++;
          Json v;
          if (!value(v)) return false;
          out.object.emplace_back(std::move(key), std::move(v));
          ws();
          if (i < s.size() && s[i] == ',') {
            i++;
            continue;
          }
          if (i < s.size() && s[i] == '}') {
            i++;
            break;
          }
          return fail("expected ',' or '}'");
        }
      }
    } else if (c == '[') {
      out = Json::make_array();
      i++;
      ws();
      if (i < s.size() && s[i] == ']') {
        i++;
      } else {
        while (true) {
          Json v;
          if (!value(v)) return false;
          out.array.push_back(std::move(v));
          ws();
          if (i < s.size() && s[i] == ',') {
            i++;
            continue;
          }
          if (i < s.size() && s[i] == ']') {
            i++;
            break;
          }
          return fail("expected ',' or ']'");
        }
      }
    } else if (c == '"') {
      out = Json::make_string({});
      ok = string(out.string);
    } else if (literal("true")) {
      out = Json{};
      out.type = Json::Type::Bool;
      out.boolean = true;
    } else if (literal("false")) {
      out = Json{};
      out.type = Json::Type::Bool;
    } else if (literal("null")) {
      out = Json{};
    } else {
      out = Json{};
      out.type = Json::Type::Number;
      ok = number(out.number);
    }
    depth--;
    return ok;
  }
};

void write_json_string(std::string& out, std::string_view s) {
  out += '"';
  for (const char ch : s) {
    const auto c = static_cast<unsigned char>(ch);
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char b[8];
          std::snprintf(b, sizeof b, "\\u%04x", c);
          out += b;
        } else {
          out += ch;
        }
    }
  }
  out += '"';
}

void write_json_value(std::string& out, const Json& v, int indent) {
  const std::string pad(static_cast<std::size_t>(indent) * 2, ' ');
  const std::string inner(static_cast<std::size_t>(indent + 1) * 2, ' ');
  switch (v.type) {
    case Json::Type::Null: out += "null"; break;
    case Json::Type::Bool: out += v.boolean ? "true" : "false"; break;
    case Json::Type::Number: {
      if (std::isfinite(v.number) && v.number == std::floor(v.number) && std::fabs(v.number) < 1e15) {
        out += std::to_string(static_cast<long long>(v.number));
      } else {
        char b[32];
        std::snprintf(b, sizeof b, "%.17g", std::isfinite(v.number) ? v.number : 0.0);
        out += b;
      }
      break;
    }
    case Json::Type::String: write_json_string(out, v.string); break;
    case Json::Type::Array:
      if (v.array.empty()) {
        out += "[]";
        break;
      }
      out += "[\n";
      for (std::size_t k = 0; k < v.array.size(); k++) {
        out += inner;
        write_json_value(out, v.array[k], indent + 1);
        out += k + 1 < v.array.size() ? ",\n" : "\n";
      }
      out += pad + "]";
      break;
    case Json::Type::Object:
      if (v.object.empty()) {
        out += "{}";
        break;
      }
      out += "{\n";
      for (std::size_t k = 0; k < v.object.size(); k++) {
        out += inner;
        write_json_string(out, v.object[k].first);
        out += ": ";
        write_json_value(out, v.object[k].second, indent + 1);
        out += k + 1 < v.object.size() ? ",\n" : "\n";
      }
      out += pad + "}";
      break;
  }
}

std::string_view strip_bom(std::string_view s) {
  if (s.size() >= 3 && s.substr(0, 3) == "\xEF\xBB\xBF") s.remove_prefix(3);
  return s;
}

}  // namespace

bool parse_json(std::string_view text, Json& out, std::string& error) {
  JsonParser p;
  p.s = strip_bom(text);
  Json v;
  if (!p.value(v)) {
    error = p.error;
    return false;
  }
  p.ws();
  if (p.i != p.s.size()) {
    error = "text after the value at byte " + std::to_string(p.i);
    return false;
  }
  out = std::move(v);
  return true;
}

std::string write_json(const Json& value) {
  std::string out;
  write_json_value(out, value, 0);
  out += '\n';
  return out;
}

// ---- Paradox script ----

namespace {

struct ScriptLexer {
  std::string_view s;
  std::size_t i = 0;

  enum class Kind { End, Word, Quoted, Equals, Open, Close, Other };
  struct Token {
    Kind kind = Kind::End;
    std::string text;
    std::size_t begin = 0, end = 0;
  };

  void skip() {
    while (i < s.size()) {
      const char c = s[i];
      if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
        i++;
      } else if (c == '#') {
        while (i < s.size() && s[i] != '\n') i++;
      } else {
        break;
      }
    }
  }
  Token next() {
    skip();
    Token t;
    t.begin = i;
    if (i >= s.size()) {
      t.end = i;
      return t;
    }
    const char c = s[i];
    if (c == '{' || c == '}') {
      t.kind = c == '{' ? Kind::Open : Kind::Close;
      i++;
    } else if (c == '=' || c == '<' || c == '>' || c == '!' || c == '?') {
      t.kind = c == '=' ? Kind::Equals : Kind::Other;
      i++;
      if (i < s.size() && s[i] == '=') {
        if (t.kind == Kind::Equals) t.kind = Kind::Other;  // "==" is a comparison, not an assignment
        i++;
      }
    } else if (c == '"') {
      t.kind = Kind::Quoted;
      i++;
      while (i < s.size() && s[i] != '"') {
        if (s[i] == '\\' && i + 1 < s.size() && (s[i + 1] == '"' || s[i + 1] == '\\')) {
          t.text += s[i + 1];
          i += 2;
        } else {
          t.text += s[i++];
        }
      }
      if (i < s.size()) i++;  // the closing quote
    } else {
      t.kind = Kind::Word;
      while (i < s.size()) {
        const char d = s[i];
        if (d == ' ' || d == '\t' || d == '\r' || d == '\n' || d == '{' || d == '}' || d == '=' || d == '"' ||
            d == '#' || d == '<' || d == '>')
          break;
        t.text += d;
        i++;
      }
    }
    t.end = i;
    return t;
  }
  // After an Open token: skips to the matching Close; returns the position just before it.
  std::size_t skip_block() {
    int depth = 1;
    while (true) {
      const Token t = next();
      if (t.kind == Kind::End) return i;
      if (t.kind == Kind::Open) depth++;
      if (t.kind == Kind::Close && --depth == 0) return t.begin;
    }
  }
};

}  // namespace

std::vector<ScriptEntry> parse_script(std::string_view text) {
  std::vector<ScriptEntry> out;
  ScriptLexer lx{text};
  ScriptLexer::Token key = lx.next();
  while (key.kind != ScriptLexer::Kind::End) {
    if (key.kind == ScriptLexer::Kind::Open) {  // a stray block: skip it whole
      lx.skip_block();
      key = lx.next();
      continue;
    }
    if (key.kind != ScriptLexer::Kind::Word && key.kind != ScriptLexer::Kind::Quoted) {
      key = lx.next();
      continue;
    }
    ScriptLexer::Token op = lx.next();
    if (op.kind != ScriptLexer::Kind::Equals && op.kind != ScriptLexer::Kind::Other) {
      key = op;  // a bare value (a list item): not an assignment
      continue;
    }
    ScriptLexer::Token value = lx.next();
    ScriptEntry e;
    e.key = key.text;
    e.begin = key.begin;
    if (value.kind == ScriptLexer::Kind::Open) {
      const std::size_t inner_begin = value.end;
      const std::size_t inner_end = lx.skip_block();
      e.block = true;
      e.value = std::string(text.substr(inner_begin, inner_end - inner_begin));
      e.end = lx.i;
    } else if (value.kind == ScriptLexer::Kind::Word || value.kind == ScriptLexer::Kind::Quoted) {
      e.value = value.text;
      e.end = value.end;
    } else {
      key = value;
      continue;
    }
    if (op.kind == ScriptLexer::Kind::Equals) out.push_back(std::move(e));
    key = lx.next();
  }
  return out;
}

std::string script_value(std::string_view text, std::string_view key) {
  for (const ScriptEntry& e : parse_script(text))
    if (!e.block && e.key == key) return e.value;
  return {};
}

std::string quote_script(std::string_view text) {
  std::string out = "\"";
  for (const char c : text) {
    if (c == '"' || c == '\\') out += '\\';
    out += c;
  }
  out += '"';
  return out;
}

// ---- descriptors ----

Descriptor parse_descriptor(std::string_view text) {
  Descriptor d;
  for (const ScriptEntry& e : parse_script(strip_bom(text))) {
    if (e.block) continue;
    std::string* field = e.key == "name"                ? &d.name
                         : e.key == "version"           ? &d.version
                         : e.key == "supported_version" ? &d.supported_version
                         : e.key == "path"              ? &d.path
                         : e.key == "archive"           ? &d.archive
                         : e.key == "remote_file_id"    ? &d.remote_file_id
                                                        : nullptr;
    if (field && field->empty()) *field = e.value;
  }
  return d;
}

std::string user_descriptor_for_workshop(std::string_view source, std::string_view folder, std::string_view id) {
  const std::string_view text = strip_bom(source);
  std::vector<std::pair<std::size_t, std::size_t>> cut;
  bool has_remote = false;
  for (const ScriptEntry& e : parse_script(text)) {
    if (e.key == "remote_file_id") has_remote = true;
    if (e.key != "path" && e.key != "archive") continue;
    std::size_t b = e.begin, en = e.end;
    // The whole line when the assignment is alone on it.
    std::size_t lb = b;
    while (lb > 0 && (text[lb - 1] == ' ' || text[lb - 1] == '\t')) lb--;
    std::size_t le = en;
    while (le < text.size() && (text[le] == ' ' || text[le] == '\t' || text[le] == '\r')) le++;
    if ((lb == 0 || text[lb - 1] == '\n') && (le == text.size() || text[le] == '\n')) {
      b = lb;
      en = le < text.size() ? le + 1 : le;
    }
    cut.emplace_back(b, en);
  }
  std::string out;
  std::size_t at = 0;
  for (const auto& [b, en] : cut) {
    if (b < at) continue;
    out.append(text.substr(at, b - at));
    at = en;
  }
  out.append(text.substr(at));
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ' || out.back() == '\t'))
    out.pop_back();
  if (!out.empty()) out += '\n';
  if (!has_remote) out += "remote_file_id=" + quote_script(id) + "\n";
  out += "path=" + quote_script(folder) + "\n";
  return out;
}

namespace {
std::vector<std::string> split(std::string_view s, char sep) {
  std::vector<std::string> parts;
  std::size_t start = 0;
  while (true) {
    const std::size_t at = s.find(sep, start);
    parts.emplace_back(s.substr(start, at == std::string_view::npos ? std::string_view::npos : at - start));
    if (at == std::string_view::npos) return parts;
    start = at + 1;
  }
}
}  // namespace

bool supports_game_version(std::string_view supported, std::string_view game) {
  const std::string want = trim(supported);
  if (want.empty()) return true;
  const std::vector<std::string> w = split(want, '.'), g = split(trim(game), '.');
  for (std::size_t k = 0; k < 2; k++) {
    if (k >= w.size() || w[k] == "*") return true;
    if (k >= g.size() || w[k] != g[k]) return false;
  }
  return true;
}

// ---- the installation ----

std::vector<std::string> parse_library_folders(std::string_view vdf) {
  std::vector<std::string> out;
  // Valve's key-value text: "path"<space>"C:\\Program Files (x86)\\Steam". Backslashes are escaped as \\.
  std::size_t at = 0;
  while ((at = vdf.find("\"path\"", at)) != std::string_view::npos) {
    at += 6;
    std::size_t q = vdf.find('"', at);
    if (q == std::string_view::npos) break;
    // Only whitespace may stand between the key and its value.
    if (vdf.substr(at, q - at).find_first_not_of(" \t\r\n") != std::string_view::npos) continue;
    std::string value;
    std::size_t k = q + 1;
    for (; k < vdf.size() && vdf[k] != '"'; k++) {
      if (vdf[k] == '\\' && k + 1 < vdf.size()) k++;
      value += vdf[k];
    }
    at = k;
    if (!value.empty()) out.push_back(value);
  }
  return out;
}

std::string parse_install_dir(std::string_view acf) {
  std::size_t at = acf.find("\"installdir\"");
  if (at == std::string_view::npos) return {};
  at = acf.find('"', at + 12);
  if (at == std::string_view::npos) return {};
  std::string value;
  for (std::size_t k = at + 1; k < acf.size() && acf[k] != '"'; k++) {
    if (acf[k] == '\\' && k + 1 < acf.size()) k++;
    value += acf[k];
  }
  return value;
}

std::optional<fs::path> find_game_dir(const std::vector<fs::path>& steam_roots) {
  std::error_code ec;
  for (const fs::path& root : steam_roots) {
    std::vector<fs::path> libs{root};
    std::string vdf;
    if (read_file(root / "steamapps" / "libraryfolders.vdf", vdf))
      for (const std::string& p : parse_library_folders(vdf)) libs.push_back(path_from_utf8(p));
    for (const fs::path& lib : libs) {
      std::string acf;
      if (!read_file(lib / "steamapps" / ("appmanifest_" + std::string(kSteamAppId) + ".acf"), acf)) continue;
      const std::string dir = parse_install_dir(acf);
      if (dir.empty()) continue;
      const fs::path game = lib / "steamapps" / "common" / path_from_utf8(dir);
      if (fs::is_directory(game, ec)) return game;
    }
  }
  return std::nullopt;
}

fs::path workshop_dir_for(const fs::path& game_dir) {
  return (game_dir / ".." / ".." / "workshop" / "content" / std::string(kSteamAppId)).lexically_normal();
}

bool read_launcher_settings(const fs::path& game_dir, Install& install, std::string& data_path, std::string& error) {
  const fs::path file = game_dir / "launcher" / "launcher-settings.json";
  std::string text;
  if (!read_file(file, text)) {
    error = path_to_utf8(file) + ": cannot be read";
    return false;
  }
  Json j;
  if (!parse_json(text, j, error) || j.type != Json::Type::Object) {
    error = path_to_utf8(file) + ": " + (error.empty() ? "not an object" : error);
    return false;
  }
  install.game_name = j.get_string("displayName", "Crusader Kings III");
  install.version = j.get_string("version");
  install.raw_version = j.get_string("rawVersion");
  if (install.raw_version.empty()) install.raw_version = install.version.substr(0, install.version.find(' '));
  const std::string exe = j.get_string("exePath");
  if (exe.empty()) {
    error = path_to_utf8(file) + ": no exePath";
    return false;
  }
  install.exe = (game_dir / "launcher" / path_from_utf8(exe)).lexically_normal();
  install.exe_args.clear();
  if (const Json* args = j.get("exeArgs"); args && args->type == Json::Type::Array)
    for (const Json& a : args->array)
      if (a.type == Json::Type::String) install.exe_args.push_back(a.string);
  data_path = j.get_string("gameDataPath");
  return true;
}

fs::path expand_data_path(std::string_view data_path, const fs::path& home, const fs::path& documents) {
  std::string_view rest = data_path;
  fs::path base;
  if (rest.substr(0, 2) == "~/") {
    base = home;
    rest.remove_prefix(2);
  } else if (rest.substr(0, 16) == "%USER_DOCUMENTS%") {
    base = documents;
    rest.remove_prefix(16);
    while (!rest.empty() && (rest.front() == '/' || rest.front() == '\\')) rest.remove_prefix(1);
  } else {
    return path_from_utf8(rest).lexically_normal();
  }
  return (base / path_from_utf8(rest)).lexically_normal();
}

std::string language_from_settings(std::string_view pdx_settings) {
  // "language"={ version=0 value="l_english" }, inside the "System" block in the game's own file.
  for (const ScriptEntry& e : parse_script(strip_bom(pdx_settings))) {
    if (!e.block) continue;
    if (e.key == "language") {
      std::string v = script_value(e.value, "value");
      if (v.substr(0, 2) == "l_") v.erase(0, 2);
      if (!v.empty()) return v;
    } else if (std::string inner = language_from_settings(e.value); !inner.empty()) {
      return inner;
    }
  }
  return {};
}

std::string sort_key(std::string_view name) {
  return core::text_util::to_lower_invariant(core::text_util::remove_diacritics(trim(name)));
}

namespace {
template <class T>
void sort_by_name(std::vector<T>& v) {
  std::stable_sort(v.begin(), v.end(), [](const T& a, const T& b) {
    const std::string ka = sort_key(a.name), kb = sort_key(b.name);
    return ka != kb ? ka < kb : a.key < b.key;
  });
}
bool has_extension(const fs::path& p, std::string_view ext) {  // ".mod" matches ".MOD": Windows' names ignore case
  std::string e = path_to_utf8(p.extension());
  for (char& c : e) c = (char)std::tolower((unsigned char)c);
  return e == ext;
}
bool is_ugc_descriptor_name(const std::string& file) {
  // ugc_<digits>.mod: a Workshop mod's descriptor in the user folder (Paradox's launcher's and ours).
  if (file.size() < 9 || file.compare(0, 4, "ugc_") != 0 || file.compare(file.size() - 4, 4, ".mod") != 0) return false;
  for (std::size_t k = 4; k < file.size() - 4; k++)
    if (file[k] < '0' || file[k] > '9') return false;
  return true;
}
bool all_digits(const std::string& s) {
  return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}
std::vector<fs::path> sorted_entries(const fs::path& dir) {
  std::vector<fs::path> out;
  std::error_code ec;
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) out.push_back(it->path());
  std::sort(out.begin(), out.end());
  return out;
}
bool same_folder(const fs::path& a, const fs::path& b) {
  std::error_code ec;
  const bool eq = fs::equivalent(a, b, ec);
  return !ec && eq;
}
}  // namespace

std::vector<DlcInfo> scan_dlc(const fs::path& game_dir) {
  std::vector<DlcInfo> out;
  std::error_code ec;
  for (const fs::path& folder : sorted_entries(game_dir / "game" / "dlc")) {
    if (!fs::is_directory(folder, ec)) continue;
    for (const fs::path& file : sorted_entries(folder)) {
      if (!has_extension(file, ".dlc") || !fs::is_regular_file(file, ec)) continue;
      std::string text;
      if (!read_file(file, text)) continue;
      DlcInfo d;
      d.key = "dlc/" + path_to_utf8(folder.filename()) + "/" + path_to_utf8(file.filename());
      d.name = script_value(strip_bom(text), "name");
      if (d.name.empty()) d.name = path_to_utf8(folder.filename());
      out.push_back(std::move(d));
    }
  }
  sort_by_name(out);
  return out;
}

std::vector<ModInfo> scan_mods(const fs::path& workshop_dir, const fs::path& user_dir) {
  std::vector<ModInfo> out;
  std::error_code ec;
  for (const fs::path& folder : sorted_entries(workshop_dir)) {
    const std::string id = path_to_utf8(folder.filename());
    if (!all_digits(id) || !fs::is_directory(folder, ec)) continue;
    fs::path descriptor = folder / "descriptor.mod";
    if (!fs::is_regular_file(descriptor, ec)) {
      descriptor.clear();
      for (const fs::path& f : sorted_entries(folder))
        if (has_extension(f, ".mod") && fs::is_regular_file(f, ec)) {
          descriptor = f;
          break;
        }
      if (descriptor.empty()) continue;
    }
    std::string text;
    if (!read_file(descriptor, text)) continue;
    const Descriptor d = parse_descriptor(text);
    if (trim(d.name).empty()) continue;
    ModInfo m;
    m.key = "mod/ugc_" + id + ".mod";
    m.name = trim(d.name);
    m.supported_version = d.supported_version;
    m.workshop = true;
    m.workshop_id = id;
    m.folder = folder;
    m.source_descriptor = descriptor;
    out.push_back(std::move(m));
  }
  const std::size_t workshop_count = out.size();
  for (const fs::path& file : sorted_entries(user_dir / "mod")) {
    const std::string fname = path_to_utf8(file.filename());
    if (!has_extension(file, ".mod") || is_ugc_descriptor_name(fname) || !fs::is_regular_file(file, ec)) continue;
    std::string text;
    if (!read_file(file, text)) continue;
    const Descriptor d = parse_descriptor(text);
    if (trim(d.name).empty()) continue;
    const std::string where = !d.path.empty() ? d.path : d.archive;
    if (where.empty()) continue;
    fs::path target = path_from_utf8(where);
    if (target.is_relative()) target = user_dir / target;
    if (!fs::exists(target, ec)) continue;
    // A second descriptor for a Workshop mod (written by some other tool) is that mod, not another one.
    // A second descriptor for a Workshop mod (written by some other tool) is that mod, not another one: remembered,
    // so that a dlc_load.json naming it still finds the mod.
    bool duplicate = false;
    for (std::size_t k = 0; k < workshop_count && !duplicate; k++)
      if (same_folder(out[k].folder, target)) {
        out[k].aliases.push_back("mod/" + fname);
        duplicate = true;
      }
    if (duplicate) continue;
    ModInfo m;
    m.key = "mod/" + fname;
    m.name = trim(d.name);
    m.supported_version = d.supported_version;
    m.folder = target;
    out.push_back(std::move(m));
  }
  sort_by_name(out);
  return out;
}

// ---- playsets ----

bool parse_playsets(std::string_view text, Playsets& out, std::string& error) {
  Json j;
  if (!parse_json(text, j, error)) return false;
  const Json* list = j.get("playsets");
  if (j.type != Json::Type::Object || !list || list->type != Json::Type::Array) {
    error = "no \"playsets\" list";
    return false;
  }
  Playsets p;
  for (const Json& item : list->array) {
    if (item.type != Json::Type::Object) {
      error = "a playset that is not an object";
      return false;
    }
    Playset ps;
    ps.name = trim(item.get_string("name"));
    if (ps.name.empty()) {
      error = "a playset with no name";
      return false;
    }
    if (const Json* mods = item.get("mods"); mods && mods->type == Json::Type::Array) {
      for (const Json& m : mods->array) {
        PlaysetMod pm{m.get_string("key"), m.get_string("name")};
        if (pm.key.empty()) continue;
        if (std::none_of(ps.mods.begin(), ps.mods.end(), [&](const PlaysetMod& x) { return x.key == pm.key; }))
          ps.mods.push_back(std::move(pm));
      }
    }
    if (const Json* dl = item.get("disabled_dlcs"); dl && dl->type == Json::Type::Array)
      for (const Json& d : dl->array)
        if (d.type == Json::Type::String && !d.string.empty()) ps.disabled_dlcs.push_back(d.string);
    p.list.push_back(std::move(ps));
  }
  const std::string current = j.get_string("current");
  for (std::size_t k = 0; k < p.list.size(); k++)
    if (p.list[k].name == current) p.current = k;
  out = std::move(p);
  return true;
}

std::string write_playsets(const Playsets& p) {
  Json root = Json::make_object();
  Json format;
  format.type = Json::Type::Number;
  format.number = 1;
  root.set("format", format);
  root.set("current", Json::make_string(p.current < p.list.size() ? p.list[p.current].name : ""));
  Json list = Json::make_array();
  for (const Playset& ps : p.list) {
    Json item = Json::make_object();
    item.set("name", Json::make_string(ps.name));
    Json mods = Json::make_array();
    for (const PlaysetMod& m : ps.mods) {
      Json mj = Json::make_object();
      mj.set("key", Json::make_string(m.key));
      mj.set("name", Json::make_string(m.name));
      mods.array.push_back(std::move(mj));
    }
    item.set("mods", std::move(mods));
    Json dl = Json::make_array();
    for (const std::string& d : ps.disabled_dlcs) dl.array.push_back(Json::make_string(d));
    item.set("disabled_dlcs", std::move(dl));
    list.array.push_back(std::move(item));
  }
  root.set("playsets", std::move(list));
  return write_json(root);
}

Playset playset_from_dlc_load(std::string_view dlc_load, const std::vector<ModInfo>& mods, std::string name) {
  Playset p;
  p.name = std::move(name);
  Json j;
  std::string error;
  if (dlc_load.empty() || !parse_json(dlc_load, j, error) || j.type != Json::Type::Object) return p;
  if (const Json* en = j.get("enabled_mods"); en && en->type == Json::Type::Array)
    for (const Json& m : en->array) {
      if (m.type != Json::Type::String) continue;
      for (const ModInfo& info : mods)
        if ((info.key == m.string ||
             std::find(info.aliases.begin(), info.aliases.end(), m.string) != info.aliases.end()) &&
            std::none_of(p.mods.begin(), p.mods.end(), [&](const PlaysetMod& x) { return x.key == info.key; }))
          p.mods.push_back({info.key, info.name});
    }
  if (const Json* dl = j.get("disabled_dlcs"); dl && dl->type == Json::Type::Array)
    for (const Json& d : dl->array)
      if (d.type == Json::Type::String && !d.string.empty()) p.disabled_dlcs.push_back(d.string);
  return p;
}

std::string trim(std::string_view s) {
  const auto is_space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
  while (!s.empty() && is_space(s.front())) s.remove_prefix(1);
  while (!s.empty() && is_space(s.back())) s.remove_suffix(1);
  return std::string(s);
}

bool name_taken(const Playsets& p, std::string_view name, std::optional<std::size_t> except) {
  const std::string key = sort_key(name);
  for (std::size_t k = 0; k < p.list.size(); k++)
    if ((!except || *except != k) && sort_key(p.list[k].name) == key) return true;
  return false;
}

std::string unused_name(const Playsets& p, const std::function<std::string(int)>& pattern) {
  for (int n = static_cast<int>(p.list.size()) + 1;; n++) {
    std::string name = pattern(n);
    if (name == pattern(n + 1)) name += " " + std::to_string(n);  // a pattern without its number (a missing locale)
    if (!name_taken(p, name)) return name;
  }
}

// ---- the lists ----

namespace {
bool dlc_disabled(const Playset& p, std::string_view key) {
  return std::find(p.disabled_dlcs.begin(), p.disabled_dlcs.end(), key) != p.disabled_dlcs.end();
}
const ModInfo* find_mod(const std::vector<ModInfo>& mods, std::string_view key) {
  for (const ModInfo& m : mods)
    if (m.key == key) return &m;
  return nullptr;
}
bool in_playset(const Playset& p, std::string_view key) {
  return std::any_of(p.mods.begin(), p.mods.end(), [&](const PlaysetMod& m) { return m.key == key; });
}
}  // namespace

std::vector<ListEntry> active_dlc(const Playset& p, const std::vector<DlcInfo>& dlcs) {
  std::vector<ListEntry> out;
  for (const DlcInfo& d : dlcs)
    if (!dlc_disabled(p, d.key)) out.push_back({d.key, d.name, true, {}});
  return out;
}
std::vector<ListEntry> inactive_dlc(const Playset& p, const std::vector<DlcInfo>& dlcs) {
  std::vector<ListEntry> out;
  for (const DlcInfo& d : dlcs)
    if (dlc_disabled(p, d.key)) out.push_back({d.key, d.name, true, {}});
  return out;
}
std::vector<ListEntry> active_mods(const Playset& p, const std::vector<ModInfo>& mods) {
  std::vector<ListEntry> out;
  for (const PlaysetMod& pm : p.mods) {
    if (const ModInfo* m = find_mod(mods, pm.key)) out.push_back({m->key, m->name, true, m->supported_version});
    else out.push_back({pm.key, pm.name.empty() ? pm.key : pm.name, false, {}});
  }
  return out;
}
std::vector<ListEntry> inactive_mods(const Playset& p, const std::vector<ModInfo>& mods) {
  std::vector<ListEntry> out;
  for (const ModInfo& m : mods)
    if (!in_playset(p, m.key)) out.push_back({m.key, m.name, true, m.supported_version});
  return out;
}
void set_dlc_active(Playset& p, std::string_view key, bool active) {
  auto& d = p.disabled_dlcs;
  d.erase(std::remove(d.begin(), d.end(), key), d.end());
  if (!active) d.emplace_back(key);
}
void activate_mod(Playset& p, const ListEntry& mod) {
  if (!in_playset(p, mod.key)) p.mods.push_back({mod.key, mod.name});
}
void deactivate_mod(Playset& p, std::string_view key) {
  p.mods.erase(std::remove_if(p.mods.begin(), p.mods.end(), [&](const PlaysetMod& m) { return m.key == key; }),
               p.mods.end());
}
std::size_t move_mod(Playset& p, std::size_t from, std::size_t to) {
  if (p.mods.empty() || from >= p.mods.size()) return from;
  to = std::min(to, p.mods.size() - 1);
  PlaysetMod m = std::move(p.mods[from]);
  p.mods.erase(p.mods.begin() + static_cast<std::ptrdiff_t>(from));
  p.mods.insert(p.mods.begin() + static_cast<std::ptrdiff_t>(to), std::move(m));
  return to;
}
std::size_t count_active_dlc(const Playset& p, const std::vector<DlcInfo>& dlcs) { return active_dlc(p, dlcs).size(); }
std::size_t count_active_mods(const Playset& p, const std::vector<ModInfo>& mods) {
  std::size_t n = 0;
  for (const PlaysetMod& pm : p.mods)
    if (find_mod(mods, pm.key)) n++;
  return n;
}

// ---- Play ----

fs::path own_dir(const Install& install) { return install.user_dir / "ck3access"; }
fs::path playsets_file(const Install& install) { return own_dir(install) / "playsets.json"; }

bool plan_launch(const Install& install, const Playset& playset, const std::vector<ModInfo>& mods,
                 const std::vector<DlcInfo>& dlcs, LaunchPlan& plan, std::string& error) {
  plan = {};
  for (const PlaysetMod& pm : playset.mods) {
    const ModInfo* m = find_mod(mods, pm.key);
    if (!m) continue;
    if (m->workshop) {
      std::string source;
      if (!read_file(m->source_descriptor, source)) {
        error = path_to_utf8(m->source_descriptor) + ": cannot be read";
        return false;
      }
      plan.writes.push_back({install.user_dir / "mod" / ("ugc_" + m->workshop_id + ".mod"),
                             user_descriptor_for_workshop(source, path_to_generic_utf8(m->folder), m->workshop_id)});
    }
    plan.enabled_mods.push_back(m->key);
  }
  for (const std::string& key : playset.disabled_dlcs)
    if (std::any_of(dlcs.begin(), dlcs.end(), [&](const DlcInfo& d) { return d.key == key; }) &&
        std::find(plan.disabled_dlcs.begin(), plan.disabled_dlcs.end(), key) == plan.disabled_dlcs.end())
      plan.disabled_dlcs.push_back(key);
  Json root = Json::make_object();
  Json en = Json::make_array(), dl = Json::make_array();
  for (const std::string& k : plan.enabled_mods) en.array.push_back(Json::make_string(k));
  for (const std::string& k : plan.disabled_dlcs) dl.array.push_back(Json::make_string(k));
  root.set("enabled_mods", std::move(en));
  root.set("disabled_dlcs", std::move(dl));
  plan.writes.push_back({install.user_dir / "dlc_load.json", write_json(root)});
  return true;
}

bool apply_launch(const Install& install, const LaunchPlan& plan, std::string& error) {
  std::error_code ec;
  const fs::path dlc_load = install.user_dir / "dlc_load.json";
  const fs::path backup = own_dir(install) / "dlc_load.before.json";
  // Once, before the first file is written: what was there before this launcher (an empty file when nothing was).
  if (!fs::exists(backup, ec)) {
    std::string old;
    if (fs::exists(dlc_load, ec) && !read_file(dlc_load, old)) {
      error = path_to_utf8(dlc_load) + ": cannot be read";
      return false;
    }
    if (!write_file_atomic(backup, old, error)) return false;
  }
  for (const FileWrite& w : plan.writes) {
    std::string existing;
    if (read_file(w.path, existing) && existing == w.content) continue;
    if (!write_file_atomic(w.path, w.content, error)) return false;
  }
  return true;
}

}  // namespace ck3::launcher
