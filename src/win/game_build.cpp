// build.h for Windows: the program file's identity is what the linker stamped into its header, read from the loaded
// image itself (so it is the file that is running): the link time and the image's size. A patched game is relinked,
// and both change.
#include "game/build.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdio>
#include <fstream>
#include <sstream>

namespace ck3::game::build {
namespace {

// The builds src/win/game_binding.cpp has a row set for, each checked live. Add one only with its rows.
struct Known { const char* id; const char* name; };
constexpr Known kVerified[] = {
    {"PE-6B12B683-07057000", "1.21.1.1 (Florin), Steam build 27144411, Windows x64"},
};

std::string file_text(const std::string& path) {
  std::ifstream f(path);
  std::stringstream out;
  out << f.rdbuf();
  std::string s = out.str();
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
  return s;
}

// The value of a string member in a small JSON file, without a JSON reader: "key": "value".
std::string json_string(const std::string& text, const std::string& key) {
  const std::size_t at = text.find("\"" + key + "\"");
  if (at == std::string::npos) return {};
  const std::size_t colon = text.find(':', at);
  const std::size_t open = colon == std::string::npos ? colon : text.find('"', colon);
  const std::size_t close = open == std::string::npos ? open : text.find('"', open + 1);
  return close == std::string::npos ? std::string() : text.substr(open + 1, close - open - 1);
}

}  // namespace

Info read() {
  Info info;
  const auto base = reinterpret_cast<const char*>(GetModuleHandleA(nullptr));
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
  char text[40];
  std::snprintf(text, sizeof text, "PE-%08lX-%08lX", static_cast<unsigned long>(nt->FileHeader.TimeDateStamp),
                static_cast<unsigned long>(nt->OptionalHeader.SizeOfImage));
  info.id = text;
  // <game>\binaries\ck3.exe: the game's folder is two levels up.
  char exe[MAX_PATH] = {};
  GetModuleFileNameA(nullptr, exe, sizeof exe);
  std::string path = exe;
  for (int up = 0; up < 2; up++) {
    const std::size_t slash = path.find_last_of("\\/");
    if (slash == std::string::npos) break;
    path.erase(slash);
  }
  info.folder = path;
  info.version = json_string(file_text(path + "\\launcher\\launcher-settings.json"), "version");
  info.titus_rev = file_text(path + "\\titus_rev.txt");
  info.clausewitz_rev = file_text(path + "\\clausewitz_rev.txt");
  return info;
}

const char* verified(const Info& info) {
  for (const Known& k : kVerified)
    if (info.id == k.id) return k.name;
  return nullptr;
}

std::string describe(const Info& info) {
  return "version " + (info.version.empty() ? std::string("(not found)") : info.version) + ", program id " +
         (info.id.empty() ? std::string("(not found)") : info.id) + ", titus " + info.titus_rev.substr(0, 12) + ", clausewitz " +
         info.clausewitz_rev.substr(0, 12);
}

}  // namespace ck3::game::build
