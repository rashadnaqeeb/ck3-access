// speech.h: Prism, loaded from the install folder by the speech thread, on both platforms.
#include "app/speech.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <mutex>
#include <thread>
#include <vector>

#include "platform.h"

namespace ck3::speech {
namespace {

struct PrismConfig {  // prism.h 0.18.2
  uint8_t version;
  void* registry;
  void* availability_callback;
  void* availability_userdata;
  uint32_t availability_poll_interval_ms, availability_debounce_samples, availability_backoff_max_ms;
  bool availability_auto_power_manage;
};

struct Line {
  std::string text;
  bool interrupt = false;
  bool silence = false;  // a silence request rather than a line
};

std::mutex g_mutex;
std::condition_variable g_wake;
std::deque<Line> g_queue;
bool g_quit = false, g_running = false, g_ended = true, g_muted = false;
std::condition_variable g_ended_cv;
std::string g_status = "not started";
// What became of the lines handed to the screen reader: Prism's answer says whether the reader TOOK a line (it does
// not say anyone heard it).
unsigned long g_sent = 0, g_refused = 0;
int g_last_error = 0;
std::function<void(const std::string&)> g_log;
// On the heap and never a static object: a std::thread that is still running when its destructor runs TERMINATES THE
// PROCESS, and static destructors run when the game exits (and when the library is unloaded). The game aborted on
// every quit, and on a reload of an unstopped core, until this was a pointer (2026-11-18).
std::thread* g_thread = nullptr;

constexpr std::size_t kHistoryMax = 500;
std::deque<std::string> g_history;
unsigned long g_history_first = 0;

void set_status(std::string s) {
  if (g_log) g_log("speech: " + s);
  std::lock_guard<std::mutex> lock(g_mutex);
  g_status = std::move(s);
}

void thread_main(std::string dir) {
  void* ctx = nullptr;
  void* backend = nullptr;
  int (*output)(void*, const char*, bool) = nullptr;
  int (*stop_backend)(void*) = nullptr;
  void (*shutdown)(void*) = nullptr;

  // Prism is loaded and the screen reader reached only when there is a line to say aloud. A muted run (every dev
  // run) therefore never touches the reader at all: no initialize, no stop, no shutdown. Until 2026-11-18 each
  // start of a muted core sent the reader a "stop speaking", which cut off whatever the person at the Mac was
  // listening to, once per reload.
  bool connected = false, spoke = false;
  auto connect = [&] {
  const std::string path = dir + "/" + platform::kPrismLibrary;
  std::string load_error;
  void* h = platform::open_library(path, &load_error);
  if (!h) set_status("no speech: " + load_error);
  else {
    auto config_init = (PrismConfig (*)())platform::library_symbol(h, "prism_config_init");
    auto init = (void* (*)(PrismConfig*))platform::library_symbol(h, "prism_init");
    auto builder_new = (void* (*)())platform::library_symbol(h, "prism_registry_builder_new");
    auto add_library = (int (*)(void*, const char*, int, size_t*))platform::library_symbol(h, "prism_registry_builder_add_library");
    auto freeze = (void* (*)(void*))platform::library_symbol(h, "prism_registry_freeze");
    auto builder_free = (void (*)(void*))platform::library_symbol(h, "prism_registry_builder_free");
    auto release = (void (*)(void*))platform::library_symbol(h, "prism_registry_release");
    auto best = (void* (*)(void*))platform::library_symbol(h, "prism_registry_acquire_best");
    auto name = (const char* (*)(void*))platform::library_symbol(h, "prism_backend_name");
    auto initialize = (int (*)(void*))platform::library_symbol(h, "prism_backend_initialize");
    output = (int (*)(void*, const char*, bool))platform::library_symbol(h, "prism_backend_output");
    stop_backend = (int (*)(void*))platform::library_symbol(h, "prism_backend_stop");
    shutdown = (void (*)(void*))platform::library_symbol(h, "prism_shutdown");
    if (!config_init || !init || !builder_new || !add_library || !freeze || !builder_free || !release || !best || !name ||
        !initialize || !output || !stop_backend || !shutdown) {
      set_status("no speech: the Prism library lacks an expected function");
    } else {
      std::vector<std::string> plugins;
      std::error_code ignored;
      for (const auto& entry : std::filesystem::directory_iterator(dir + "/prism-plugins", ignored))
        if (entry.path().extension() == platform::kLibraryExtension) plugins.push_back(entry.path().string());
      std::sort(plugins.begin(), plugins.end());
      void* builder = builder_new();
      int added = 0;
      for (const std::string& p : plugins) {  // a plugin whose reader is not installed fails to load and changes nothing
        size_t count = 0;
        if (builder && add_library(builder, p.c_str(), -1, &count) == 0) added++;
      }
      void* registry = builder ? freeze(builder) : nullptr;
      if (builder) builder_free(builder);
      PrismConfig cfg = config_init();
      cfg.registry = registry;
      ctx = init(&cfg);
      if (registry) release(registry);
      backend = ctx ? best(ctx) : nullptr;
      if (!ctx) set_status("no speech: prism_init failed");
      else if (!backend) set_status("no speech: Prism found no backend");
      else {
        const int err = initialize(backend);  // 15 = already initialized, which is fine
        const char* n = name(backend);
        if (err != 0 && err != 15) { set_status("no speech: backend initialize returned " + std::to_string(err)); backend = nullptr; }
        else set_status(std::string("backend ") + (n ? n : "?") + ", " + std::to_string(added) + " of " + std::to_string(plugins.size()) + " plugin file(s) added");
      }
    }
  }

  };

  for (;;) {
    Line line;
    {
      std::unique_lock<std::mutex> lock(g_mutex);
      g_wake.wait(lock, [] { return g_quit || !g_queue.empty(); });
      if (g_quit) break;
      line = std::move(g_queue.front());
      g_queue.pop_front();
    }
    // The reader is only told to stop when a line of the mod's own may still be in its mouth: what else it is
    // saying is not the mod's to cut off.
    if (line.silence && !spoke) continue;
    if (!connected) { connect(); connected = true; }
    if (!backend) continue;
    if (line.silence) { stop_backend(backend); spoke = false; }
    else {
      const int err = output(backend, line.text.c_str(), line.interrupt);
      spoke = true;
      std::lock_guard<std::mutex> lock(g_mutex);
      g_sent++;
      if (err != 0) { g_refused++; g_last_error = err; }
    }
  }
  // The context is shut down here, on the thread that made it. The library itself stays loaded: unloading Prism
  // under a screen reader's plugin is not worth the risk, and the next core finds it already there.
  if (ctx && shutdown) shutdown(ctx);
  std::lock_guard<std::mutex> lock(g_mutex);
  g_ended = true;
  g_ended_cv.notify_all();
}

}  // namespace

void start(const std::string& dir, std::function<void(const std::string&)> log) {
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_running) return;
    g_running = true;
    g_quit = false;
    g_ended = false;
    g_status = "the screen reader is not connected: nothing has been said aloud yet";
  }
  g_log = std::move(log);
  g_thread = new std::thread(thread_main, dir);
}

void speak(std::string_view text, bool interrupt) {
  if (text.empty()) return;
  std::lock_guard<std::mutex> lock(g_mutex);
  // An interrupting line makes everything still waiting pointless.
  g_history.push_back((interrupt ? "!" : "") + std::string(text));
  if (g_history.size() > kHistoryMax) { g_history.pop_front(); g_history_first++; }
  if (g_muted) return;
  if (interrupt) g_queue.clear();
  g_queue.push_back({std::string(text), interrupt, false});
  g_wake.notify_one();
}

void set_muted(bool muted) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_muted = muted;
  if (muted) {
    g_queue.clear();
    g_queue.push_back({{}, false, true});
    g_wake.notify_one();
  }
}

bool muted() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_muted;
}

void speak_aloud(std::string_view text) {
  if (text.empty()) return;
  std::lock_guard<std::mutex> lock(g_mutex);
  g_queue.push_back({std::string(text), true, false});
  g_history.push_back("!" + std::string(text));
  if (g_history.size() > kHistoryMax) { g_history.pop_front(); g_history_first++; }
  g_wake.notify_one();
}

void silence() {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_queue.clear();
  g_queue.push_back({{}, false, true});
  g_wake.notify_one();
}

void stop() {
  std::unique_lock<std::mutex> lock(g_mutex);
  if (!g_running) return;
  g_quit = true;
  g_wake.notify_one();
  const bool ended = g_ended_cv.wait_for(lock, std::chrono::seconds(2), [] { return g_ended; });
  g_running = false;
  g_queue.clear();
  lock.unlock();
  // Joined, not just signalled: the thread's last instructions live in this library, which may be unloaded next.
  if (ended) g_thread->join();
  else {
    g_thread->detach();
    if (g_log) g_log("speech: the thread did not end in time");
  }
  delete g_thread;
  g_thread = nullptr;
}

std::string status() {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_sent == 0) return g_status;
  std::string s = g_status + "; " + std::to_string(g_sent) + " line(s) handed to it, " + std::to_string(g_refused) + " refused";
  if (g_refused) s += " (the last error: " + std::to_string(g_last_error) + ")";
  return s;
}

std::string history(unsigned long since) {
  std::lock_guard<std::mutex> lock(g_mutex);
  const unsigned long start = std::max(since, g_history_first);
  const unsigned long next = g_history_first + g_history.size();
  std::string out = "cursor: " + std::to_string(next) + "\n";
  for (unsigned long i = start; i < next; i++) out += std::to_string(i) + ": " + g_history[i - g_history_first] + "\n";
  return out;
}

}  // namespace ck3::speech
