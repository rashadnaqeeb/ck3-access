#include "game/record.h"

#include <map>
#include <tuple>

namespace ck3::game::record {
namespace {

bool g_on = false;
int g_generation = 0;
using Question = std::tuple<std::string, const void*, std::string>;
std::map<Question, std::size_t> g_index;   // where each question's answer is in g_answers
std::vector<Answer> g_answers;

}  // namespace

bool on() { return g_on; }

void start() {
  g_answers.clear();
  g_index.clear();
  g_on = true;
  ++g_generation;
}

void stop() {
  g_on = false;
  g_answers.clear();
  g_index.clear();
}

int generation() { return g_generation; }

void answer(std::string_view fn, const void* about, std::string arg, core::Json result) {
  if (!g_on) return;
  Question q{std::string(fn), about, arg};
  if (const auto it = g_index.find(q); it != g_index.end()) {
    g_answers[it->second].result = std::move(result);
    return;
  }
  g_index.emplace(std::move(q), g_answers.size());
  g_answers.push_back({std::string(fn), about, std::move(arg), std::move(result)});
}

std::vector<Answer> answers() { return g_answers; }

}  // namespace ck3::game::record
