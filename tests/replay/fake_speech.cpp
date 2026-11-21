// The replay's speech (app/speech.h): every line kept in order, nothing said.
#include <string>
#include <vector>

#include "app/speech.h"

namespace ck3::speech {
namespace {
std::vector<std::string> g_lines;
}  // namespace

void start(const std::string&, std::function<void(const std::string&)>) {}
void speak(std::string_view text, bool interrupt) {
  if (!text.empty()) g_lines.push_back((interrupt ? "!" : "") + std::string(text));
}
void set_muted(bool) {}
bool muted() { return true; }
void speak_aloud(std::string_view text) { speak(text, false); }
void silence() {}
void stop() {}
std::string status() { return "the replay's"; }
std::string history(unsigned long since) {
  std::string out = "cursor: " + std::to_string(g_lines.size()) + "\n";
  for (unsigned long i = since; i < g_lines.size(); ++i) out += std::to_string(i) + ": " + g_lines[i] + "\n";
  return out;
}

}  // namespace ck3::speech
