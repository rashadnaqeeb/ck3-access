// build.h for the Mac: the program file's identity is the UUID the linker stamps into it (LC_UUID), read from the
// loaded image itself, so it is the file that is running and not whatever is on disk now.
#include "game/build.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <sstream>
#include <stdlib.h>
#include <sys/param.h>

namespace ck3::game::build {
namespace {

// The builds src/game's layout tables were read from and checked on, live. Add one only after re-verifying them.
struct Known { const char* id; const char* name; };
constexpr Known kVerified[] = {
    {"AAE77BB2-99BF-3496-B8B9-F3FE260CC8C0", "1.21.0 (Florin), Steam build 26622941, Mac arm64"},
    {"31E32348-C919-3128-9105-433D1676F52F", "1.21.0 (Florin), Steam build 26757580, Mac arm64"},
    {"2D8B91EA-401A-3059-9AC2-FBC00A1D4F6E", "1.21.0.3 (Florin), Steam build 26785313, Mac arm64"},
    {"2C8E253D-E5B9-3CBA-B500-DBAEEE9A1201", "1.21.1.1 (Florin), Steam build 27144411, Mac arm64"},
    {"45492BD0-ECBE-38E9-9132-1B840924979B", "1.21.2 (Florin), Steam build 27406151, Mac arm64"},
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
  // With the loader inserted the game is not image 0: find the image that is the program.
  for (uint32_t i = 0; i < _dyld_image_count(); i++) {
    const auto* header = reinterpret_cast<const mach_header_64*>(_dyld_get_image_header(i));
    if (!header || header->magic != MH_MAGIC_64 || header->filetype != MH_EXECUTE) continue;
    const auto* command = reinterpret_cast<const load_command*>(header + 1);
    for (uint32_t c = 0; c < header->ncmds; c++) {
      if (command->cmd == LC_UUID) {
        const uint8_t* u = reinterpret_cast<const uuid_command*>(command)->uuid;
        char text[40];
        std::snprintf(text, sizeof text, "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X", u[0], u[1],
                      u[2], u[3], u[4], u[5], u[6], u[7], u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15]);
        info.id = text;
      }
      command = reinterpret_cast<const load_command*>(reinterpret_cast<const char*>(command) + command->cmdsize);
    }
    break;
  }
  // <game>/binaries/ck3.app/Contents/MacOS/ck3: the game's folder is five levels up.
  char raw[MAXPATHLEN], real[MAXPATHLEN];
  uint32_t size = sizeof raw;
  if (_NSGetExecutablePath(raw, &size) == 0 && realpath(raw, real)) {
    std::string path = real;
    for (int up = 0; up < 5; up++) {
      const std::size_t slash = path.rfind('/');
      if (slash == std::string::npos) break;
      path.erase(slash);
    }
    info.folder = path;
    info.version = json_string(file_text(path + "/launcher/launcher-settings.json"), "version");
    info.titus_rev = file_text(path + "/titus_rev.txt");
    info.clausewitz_rev = file_text(path + "/clausewitz_rev.txt");
  }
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
