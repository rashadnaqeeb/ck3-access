#include "app/modelled_screen.h"

#include "app/app.h"
#include "game/keys.h"

namespace ck3::app {
namespace {
std::string g_fail_key;   // dev: see fail_on_request
}  // namespace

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
  const game::Surface s = surface_now();
  if (!s.widget) {
    // Closed. Whatever was wrong, the next time it opens is a new try (another page of it may fit the model).
    if (given_up_)
      for (const auto& [layer, surface] : claims_) claim(layer, surface);
    given_up_ = false;
    failing_since_ = -1;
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

void ModelledScreen::missing(std::string_view what) {
  if (!missing_.empty()) missing_ += ", ";
  missing_ += what;
}

game::Widget ModelledScreen::need(game::Widget under, std::string_view name) {
  const game::Widget found = under ? game::find(under, name) : nullptr;
  if (!found) missing(name);
  return found;
}

void ModelledScreen::build(core::GraphBuilder& b) {
  const game::Surface s = surface_now();
  if (!game::is_widget(s.widget)) return;
  missing_.clear();
  model(b, s);
  if (!g_fail_key.empty() && g_fail_key == key_) missing("a part, on request");
  if (missing_.empty() && !b.empty()) { failing_since_ = -1; return; }
  const int frame = current_frame();
  if (failing_since_ < 0) { failing_since_ = frame; return; }
  if (frame - failing_since_ < kGiveUpAfter) return;
  given_up_ = true;
  for (const auto& [layer, surface] : claims_) release(layer, surface);
  log_line("screen " + key_ + ": THE MODEL DOES NOT FIT what the game shows in " + layer_name_ + "/" + surface_name_ + ": " +
           (missing_.empty() ? std::string("it built nothing") : "not found: " + missing_) +
           ". The fallback reads the surface until it closes. (A game patch, or a mod of the game's interface?)");
}

}  // namespace ck3::app
