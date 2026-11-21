#include "core/json.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace ck3::core {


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

void write_number(std::string& out, double n) {
  if (std::isfinite(n) && n == std::floor(n) && std::fabs(n) < 1e15) {
    out += std::to_string(static_cast<long long>(n));
  } else {
    char b[32];
    std::snprintf(b, sizeof b, "%.17g", std::isfinite(n) ? n : 0.0);
    out += b;
  }
}

void write_compact(std::string& out, const Json& v) {
  switch (v.type) {
    case Json::Type::Null: out += "null"; break;
    case Json::Type::Bool: out += v.boolean ? "true" : "false"; break;
    case Json::Type::Number: write_number(out, v.number); break;
    case Json::Type::String: write_json_string(out, v.string); break;
    case Json::Type::Array:
      out += '[';
      for (std::size_t k = 0; k < v.array.size(); k++) {
        if (k) out += ',';
        write_compact(out, v.array[k]);
      }
      out += ']';
      break;
    case Json::Type::Object:
      out += '{';
      for (std::size_t k = 0; k < v.object.size(); k++) {
        if (k) out += ',';
        write_json_string(out, v.object[k].first);
        out += ':';
        write_compact(out, v.object[k].second);
      }
      out += '}';
      break;
  }
}

void write_json_value(std::string& out, const Json& v, int indent) {
  const std::string pad(static_cast<std::size_t>(indent) * 2, ' ');
  const std::string inner(static_cast<std::size_t>(indent + 1) * 2, ' ');
  switch (v.type) {
    case Json::Type::Null: out += "null"; break;
    case Json::Type::Bool: out += v.boolean ? "true" : "false"; break;
    case Json::Type::Number: write_number(out, v.number); break;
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

}  // namespace

std::string_view strip_bom(std::string_view s) {
  if (s.size() >= 3 && s.substr(0, 3) == "\xEF\xBB\xBF") s.remove_prefix(3);
  return s;
}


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

std::string write_json_compact(const Json& value) {
  std::string out;
  write_compact(out, value);
  return out;
}

}  // namespace ck3::core
