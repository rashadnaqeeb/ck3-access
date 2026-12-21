#include "app/modelled_screen.h"

#include <algorithm>
#include <functional>
#include <set>
#include <unordered_set>

#include "app/app.h"
#include "app/speech.h"
#include "core/controls.h"
#include "core/loc.h"
#include "game/keys.h"

namespace ck3::app {
namespace {
std::string g_fail_key;   // dev: see fail_on_request
std::vector<std::string> g_give_ups;
std::set<std::string, std::less<>> g_given_up_now;   // the screens that have given up now
}  // namespace

const std::vector<std::string>& ModelledScreen::give_ups() { return g_give_ups; }
bool ModelledScreen::given_up_now(std::string_view key) { return g_given_up_now.count(key) != 0; }

bool ModelledScreen::window_shown(const std::string& cls, const std::string& layer, const std::string& name) {
  if (const auto w = view_now(cls)) {
    for (const game::Widget x : *w)
      if (game::is_widget(x) && !game::hidden(x)) return true;
    return false;
  }
  const game::Surface s = showing(layer, name);
  return s.widget && game::is_widget(s.widget) && !game::hidden(s.widget);
}

void ModelledScreen::fail_on_request(std::string key) { g_fail_key = std::move(key); }

ModelledScreen::ModelledScreen(std::string key, std::string layer, std::string surface, int fixed_layer)
    : key_(std::move(key)), layer_name_(std::move(layer)), surface_name_(std::move(surface)), fixed_layer_(fixed_layer) {
  claims_.emplace_back(layer_name_, surface_name_);
  claim_views_.emplace_back();
  claim(layer_name_, surface_name_);
}

void ModelledScreen::known_by(std::vector<std::string> view_classes) {
  views_ = std::move(view_classes);
  for (const std::string& cls : views_) claim_view(cls);
}

void ModelledScreen::also_known_by(std::string view_class, std::string layer, std::string surface) {
  claim_view(view_class);
  also_views_.push_back(view_class);
  also_claim(std::move(layer), std::move(surface));
  claim_views_.back() = std::move(view_class);
}

// The topmost surface showing that is one of `windows` (and that `accept` takes, when given).
static game::Surface topmost_of(const std::vector<game::Widget>& windows, const std::function<bool(const game::Surface&)>& accept) {
  const std::vector<game::Surface>& all = surfaces_now();
  for (auto it = all.rbegin(); it != all.rend(); ++it)
    if (std::find(windows.begin(), windows.end(), it->widget) != windows.end() && (!accept || accept(*it))) return *it;
  return {};
}

game::Surface ModelledScreen::surface_of(const std::string& cls, const std::string& layer, const std::string& name) {
  if (const auto w = view_now(cls)) return topmost_of(*w, {});
  return showing(layer, name);
}

game::Surface ModelledScreen::surface_now() const {
  for (const std::string& cls : views_) {
    const auto w = view_now(cls);
    if (!w) continue;   // the game cannot say for this one
    return topmost_of(*w, [this](const game::Surface& s) { return accepts(s); });   // none: not showing
  }
  return showing(layer_name_, surface_name_);
}

void ModelledScreen::also_claim(std::string layer, std::string surface) {
  claim(layer, surface);
  claims_.emplace_back(std::move(layer), std::move(surface));
  claim_views_.emplace_back();
}

bool ModelledScreen::is_active() {
  game::Surface s = surface_now();
  // The list of surfaces is read every third tick; a window closed since then is closed now. Its controls must not
  // be read in between: a closing window's check box said "off" as Escape closed it (2026-11-20).
  if (s.widget && (!game::is_widget(s.widget) || game::hidden(s.widget))) s.widget = nullptr;
  if (!s.widget) {
    // Closed. Whatever was wrong, the next time it opens is a new try (another page of it may fit the model).
    if (given_up_) {
      g_given_up_now.erase(key_);
      for (const auto& [layer, surface] : claims_) claim(layer, surface);
      for (const auto& [cls, w] : given_back_) take_back(cls, w);
      given_back_.clear();
    }
    given_up_ = false;
    return false;
  }
  if (given_up_ || !ready(s)) return false;
  order_ = fixed_layer_ ? fixed_layer_ : 1000 + s.order;
  return true;
}

std::string ModelledScreen::screen_name() const {
  const game::Surface s = surface_now();
  const game::Widget title = game::is_widget(s.widget) ? game::find(s.widget, "header_text") : nullptr;
  return title ? game::label_of(title) : std::string();
}

std::vector<core::ScreenAction> ModelledScreen::actions() {
  return {{std::string(core::action_ids::Back), [] { game::keys::pass_to_game(game::keys::Escape); }}};
}

void Parts::missing(std::string_view what) {
  if (!missing_.empty()) missing_ += ", ";
  missing_ += what;
}

void Parts::waiting(std::string_view what) {
  if (!waiting_.empty()) waiting_ += ", ";
  waiting_ += what;
}

game::Widget Parts::need(game::Widget under, std::string_view name) {
  const game::Widget found = under ? game::find(under, name) : nullptr;
  if (!found) lacking(name, under && game::find_any(under, name));
  return found;
}

void Parts::lost(std::string_view what) {
  if (!lost_.empty()) lost_ += ", ";
  lost_ += what;
}

game::Widget Parts::find(game::Widget under, std::string_view name) {
  if (!under) return nullptr;
  if (const game::Widget found = game::find(under, name)) return found;
  if (!game::find_any(under, name)) lost(name);
  return nullptr;
}

game::Widget Parts::essential(game::Widget under, std::string_view name) {
  if (!under) return nullptr;
  if (const game::Widget found = game::find(under, name)) return found;
  if (!game::find_any(under, name)) missing(name);
  return nullptr;
}

std::string Parts::text_any(game::Widget under, std::string_view name) {
  if (!under) return {};
  const game::Widget w = game::find_any(under, name);
  if (!w) lost(name);
  return w && game::is_text(w) ? game::speakable(game::raw_text(w)) : std::string();
}

void Parts::expect(game::Widget under, std::string_view name) {
  if (under && !game::find_any(under, name)) lost(name);
}

game::Surface Parts::surface(const std::string& layer, const std::string& name) {
  const game::Surface s = showing(layer, name);
  if (s.widget) return s;
  const game::Widget root = game::root();
  if (!root) return s;
  for (game::Widget l : game::children(root)) {
    if (game::name(l) != layer) continue;
    for (game::Widget k : game::children(l))
      if (game::name(k) == name) return s;   // there, hidden
  }
  lost(layer + "/" + name);
  return s;
}

bool report_missing(Parts& parts, std::string_view key) {
  const std::string lost = parts.all_lost();
  if (lost.empty()) {
    parts.reported.clear();
    return false;
  }
  if (lost != parts.reported) {
    parts.reported = lost;
    g_give_ups.push_back(std::string(key) + ": not found: " + lost);
    log_line(std::string(key) + ": PART OF IT DOES NOT FIT what the game shows: not found: " + lost +
             ". It reads what it can. (A game patch, or a mod of the game's interface?)");
  }
  return true;
}

void build_checked(core::GraphBuilder& b, Parts& parts, std::string_view key, const std::function<void()>& model) {
  parts.clear();
  model();
  if (!g_fail_key.empty() && g_fail_key == key) parts.missing("a part, on request");
  const bool news = parts.all_lost() != parts.reported;
  if (!report_missing(parts, key)) return;
  // Said once when it is found (the row is there for later): a screen always up, the hub, would not be read from
  // its first row.
  if (news) speech::speak(loc::text("screen.part_missing"), false);
  b.discard();
  b.begin_stop(core::Key(std::string(key) + ":notice"));
  b.add_item(core::ControlId::structural(core::Key(std::string(key) + ":notice")),
             core::controls::text([] { return loc::text("screen.part_missing"); }));
  parts.clear();
  model();
}

std::string Parts::text(game::Widget under, std::string_view name) {
  const game::Widget w = find(under, name);
  return w && game::is_text(w) ? game::speakable(game::raw_text(w)) : std::string();
}

namespace {
bool g_sweeping = true;
}  // namespace

void set_sweeping(bool on) { g_sweeping = on; }

void sweep(core::GraphBuilder& b, ItemNodes& nodes, const std::vector<game::Surface>& surfaces, std::string_view key,
           std::string& logged_last) {
  if (!g_sweeping) return;
  // Every widget the model read, and each widget above one (a control holding a text the model read).
  const std::unordered_set<const void*>& read = b.references();
  std::unordered_set<const void*> holds;
  for (const void* r : read) {
    const game::Widget start = const_cast<void*>(r);
    if (!game::class_key(start)) continue;   // not a widget: a character, a title
    int guard = 0;
    for (game::Widget w = start; w && guard < game::kMaxDepth && holds.insert(w).second; w = game::parent(w), guard++) {}
  }
  auto covered = [&](game::Widget w) {
    if (holds.count(w)) return true;   // read, or holds what was read
    int guard = 0;
    for (game::Widget p = game::parent(w); p && guard < game::kMaxDepth; p = game::parent(p), guard++)
      if (read.count(p)) return true;   // under what was read
    return false;
  };
  const std::string k(key);
  std::string logged;
  bool begun = false;
  for (const game::Surface& s : surfaces) {
    if (!game::is_widget(s.widget) || game::hidden(s.widget)) continue;
    const std::vector<game::Item> items = game::items(s.widget);
    for (std::size_t i = 0; i < items.size(); i++) {
      const game::Item& item = items[i];
      if (!item.button || covered(item.widget)) continue;
      // A window's header is its title (the screen's name) and its Close or Back (Escape does it).
      if (item.key.find("/header/") != std::string::npos) continue;
      // Nothing to call it by (no text, no caption, no tooltip): the button behind a window that closes it on a
      // click outside, a picture's frame.
      const std::string label = nodes.label(items, i, current_frame());
      if (label.empty()) continue;
      if (!begun) b.begin_stop(core::Key(k + ":unread")).push_context(loc::text("section.more"));
      begun = true;
      b.add_item(ItemNodes::id(item, k + ":unread:" + s.layer + "/" + s.name), nodes.node(s, item, label));
      logged += (logged.empty() ? "" : ", ") + s.layer + "/" + s.name + item.key + " (" + label + ")";
    }
  }
  if (begun) b.pop_context();
  if (logged != logged_last && !logged.empty())
    log_line("screen " + k + ": NOT READ BY ITS MODEL, read in its last stop: " + logged);
  logged_last = std::move(logged);
}

void ModelledScreen::build(core::GraphBuilder& b) {
  const game::Surface s = surface_now();
  if (!game::is_widget(s.widget)) return;
  parts_.clear();
  model(b, s);
  if (!g_fail_key.empty() && g_fail_key == key_) missing("a part, on request");
  const std::string& lost = parts_.missing_list();
  if (lost.empty()) {   // it fits, or is waiting for a part to be shown; a part that is not essential may be lost
    if (!parts_.is_waiting() && !b.empty() && sweeps()) {
      std::vector<game::Surface> mine{surface_now()};
      for (std::size_t c = 1; c < claims_.size(); ++c)
        mine.push_back(claim_views_[c].empty() ? showing(claims_[c].first, claims_[c].second)
                                               : surface_of(claim_views_[c], claims_[c].first, claims_[c].second));
      sweep(b, sweep_nodes_, mine, key_, swept_);
    }
    if (!parts_.lost_list().empty() && parts_.lost_list() != parts_.reported) {
      parts_.reported = parts_.lost_list();
      g_give_ups.push_back(key_ + ": lost: " + parts_.reported);
      log_line("screen " + key_ + ": PART OF THE WINDOW IS NOT WHERE THE MODEL LOOKS in " + layer_name_ + "/" +
               surface_name_ + ": not found: " + parts_.reported +
               ". Its rows are left out; the rest is read. (A game patch, or a mod of the game's interface?)");
    }
    return;
  }
  b.discard();   // half a reading of a window the model does not fit: the fallback's, from the next render, is the one heard
  given_up_ = true;
  g_given_up_now.insert(key_);
  g_give_ups.push_back(key_ + ": not found: " + lost);
  for (const auto& [layer, surface] : claims_) release(layer, surface);
  given_back_.clear();
  for (const std::string& cls : views_) given_back_.emplace_back(cls, s.widget);
  for (std::size_t c = 1; c < claims_.size(); ++c)
    if (!claim_views_[c].empty())
      given_back_.emplace_back(claim_views_[c], surface_of(claim_views_[c], claims_[c].first, claims_[c].second).widget);
  for (const auto& [cls, w] : given_back_) give_back(cls, w);
  log_line("screen " + key_ + ": THE MODEL DOES NOT FIT what the game shows in " + layer_name_ + "/" + surface_name_ + ": " +
           "not found: " + lost +
           ". The fallback reads the surface until it closes. (A game patch, or a mod of the game's interface?)");
}

}  // namespace ck3::app
