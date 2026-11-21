#include "app/modelled_screen.h"

#include "app/app.h"
#include "app/speech.h"
#include "core/controls.h"
#include "core/loc.h"
#include "game/keys.h"

namespace ck3::app {
namespace {
std::string g_fail_key;   // dev: see fail_on_request
std::vector<std::string> g_give_ups;
}  // namespace

const std::vector<std::string>& ModelledScreen::give_ups() { return g_give_ups; }

void ModelledScreen::fail_on_request(std::string key) { g_fail_key = std::move(key); }

ModelledScreen::ModelledScreen(std::string key, std::string layer, std::string surface, int fixed_layer)
    : key_(std::move(key)), layer_name_(std::move(layer)), surface_name_(std::move(surface)), fixed_layer_(fixed_layer) {
  claims_.emplace_back(layer_name_, surface_name_);
  claim(layer_name_, surface_name_);
}

void ModelledScreen::also_claim(std::string layer, std::string surface) {
  claim(layer, surface);
  claims_.emplace_back(std::move(layer), std::move(surface));
}

bool ModelledScreen::is_active() {
  game::Surface s = surface_now();
  // The list of surfaces is read every third tick; a window closed since then is closed now. Its controls must not
  // be read in between: a closing window's check box said "off" as Escape closed it (2026-11-20).
  if (s.widget && (!game::is_widget(s.widget) || game::hidden(s.widget))) s.widget = nullptr;
  if (!s.widget) {
    // Closed. Whatever was wrong, the next time it opens is a new try (another page of it may fit the model).
    if (given_up_)
      for (const auto& [layer, surface] : claims_) claim(layer, surface);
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

game::Widget Parts::find(game::Widget under, std::string_view name) {
  if (!under) return nullptr;
  if (const game::Widget found = game::find(under, name)) return found;
  if (!game::find_any(under, name)) missing(name);
  return nullptr;
}

std::string Parts::text_any(game::Widget under, std::string_view name) {
  if (!under) return {};
  const game::Widget w = game::find_any(under, name);
  if (!w) missing(name);
  return w && game::is_text(w) ? game::speakable(game::raw_text(w)) : std::string();
}

void Parts::expect(game::Widget under, std::string_view name) {
  if (under && !game::find_any(under, name)) missing(name);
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
  missing(layer + "/" + name);
  return s;
}

bool report_missing(Parts& parts, std::string_view key) {
  const std::string lost = parts.missing_list();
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
  const bool news = parts.missing_list() != parts.reported;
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

void ModelledScreen::build(core::GraphBuilder& b) {
  const game::Surface s = surface_now();
  if (!game::is_widget(s.widget)) return;
  parts_.clear();
  model(b, s);
  if (!g_fail_key.empty() && g_fail_key == key_) missing("a part, on request");
  const std::string& lost = parts_.missing_list();
  if (lost.empty()) return;   // whole, or waiting for a part to be shown
  b.discard();   // half a reading of a window the model does not fit: the fallback's, from the next render, is the one heard
  given_up_ = true;
  g_give_ups.push_back(key_ + ": not found: " + lost);
  for (const auto& [layer, surface] : claims_) release(layer, surface);
  log_line("screen " + key_ + ": THE MODEL DOES NOT FIT what the game shows in " + layer_name_ + "/" + surface_name_ + ": " +
           "not found: " + lost +
           ". The fallback reads the surface until it closes. (A game patch, or a mod of the game's interface?)");
}

}  // namespace ck3::app
