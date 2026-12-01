#include "core/settings.h"

#include <algorithm>
#include <cmath>

#include "core/loc.h"

namespace ck3::core::settings {

std::string Setting::label() const { return loc::text(label_key_); }

std::string Setting::full_path() const {
  std::string path = key_;
  for (const Category* p = parent_; p && p->parent_; p = p->parent_)
    if (p->in_path()) path = p->key_ + "." + path;
  return path;
}

void Setting::changed() {
  if (store_) store_->mark_dirty();
}

// ---- Category ----

Setting* Category::child(std::string_view key) const {
  for (const auto& c : children_)
    if (c->key() == key) return c.get();
  return nullptr;
}

void Category::adopt(std::unique_ptr<Setting> child) {
  child->parent_ = this;
  // the store reaches everything under the root, however deep and whenever it was added
  std::vector<Setting*> look{child.get()};
  for (std::size_t i = 0; i < look.size(); ++i) {
    look[i]->store_ = store_;
    if (auto* c = dynamic_cast<Category*>(look[i]))
      for (const auto& k : c->children_) look.push_back(k.get());
  }
  children_.push_back(std::move(child));
}

void Category::reset_to_default() {
  for (const auto& c : children_) c->reset_to_default();
}

// ---- the values ----

void Bool::set(bool v) {
  if (v == value_) return;
  value_ = v;
  changed();
}

std::optional<Json> Bool::value() const {
  Json j;
  j.type = Json::Type::Bool;
  j.boolean = value_;
  return j;
}

void Bool::load(const Json& saved) {
  if (saved.type == Json::Type::Bool) value_ = saved.boolean;
}

void Int::set(int v) {
  v = std::clamp(v, min_, max_);
  if (v == value_) return;
  value_ = v;
  changed();
}

std::optional<Json> Int::value() const {
  Json j;
  j.type = Json::Type::Number;
  j.number = value_;
  return j;
}

void Int::load(const Json& saved) {
  if (saved.type == Json::Type::Number && std::isfinite(saved.number))
    value_ = std::clamp(static_cast<int>(std::lround(saved.number)), min_, max_);
}

int Choice::index() const {
  for (std::size_t i = 0; i < options_.size(); ++i)
    if (options_[i].id == value_) return static_cast<int>(i);
  return -1;
}

void Choice::set(const std::string& id) {
  if (id == value_ || std::none_of(options_.begin(), options_.end(), [&](const Option& o) { return o.id == id; })) return;
  value_ = id;
  changed();
}

void Choice::load(const Json& saved) {
  if (saved.type != Json::Type::String) return;
  if (std::any_of(options_.begin(), options_.end(), [&](const Option& o) { return o.id == saved.string; }))
    value_ = saved.string;
}

Binding::Binding(InputAction& action)
    : Setting(action.key(), std::string()), action_(action), defaults_(action.bindings()) {
  action_.on_bindings_changed([this] {
    if (!loading_) changed();
  });
}

Binding::~Binding() { action_.on_bindings_changed({}); }

void Binding::reset_to_default() {
  if (action_.bindings() == defaults_) return;
  loading_ = true;   // one save, not one per chord
  action_.clear_bindings();
  for (const Chord& c : defaults_) action_.bind(c);
  loading_ = false;
  changed();
}

std::optional<Json> Binding::value() const {
  Json out = Json::make_array();
  for (const Chord& c : action_.bindings()) out.array.push_back(Json::make_string(c.serialize()));
  return out;
}

void Binding::load(const Json& saved) {
  if (saved.type != Json::Type::Array) return;
  std::vector<Chord> chords;
  for (const Json& j : saved.array) {
    if (j.type != Json::Type::String) continue;
    const Chord c = Chord::deserialize(j.string);
    if (c.key >= 0) chords.push_back(c);
  }
  loading_ = true;
  action_.clear_bindings();
  for (const Chord& c : chords) action_.bind(c);
  loading_ = false;
}

// ---- Store ----

Store::Store() : root_(std::make_unique<Category>("", "")) { root_->store_ = this; }

void Store::index(const Setting& s, std::map<std::string, Setting*>& out) const {
  if (const auto* c = dynamic_cast<const Category*>(&s)) {
    for (const auto& k : c->children()) index(*k, out);
    return;
  }
  out[s.full_path()] = const_cast<Setting*>(&s);
}

Setting* Store::find(std::string_view path) const {
  std::map<std::string, Setting*> all;
  index(*root_, all);
  const auto it = all.find(std::string(path));
  return it == all.end() ? nullptr : it->second;
}

Store::Loaded Store::load(std::string_view text, std::string* error) {
  Json doc;
  std::string why;
  if (!parse_json(strip_bom(text), doc, why) || doc.type != Json::Type::Object) {
    if (error) *error = why.empty() ? "not a JSON object" : why;
    return Loaded::Unreadable;
  }
  const Json* version = doc.get(kVersionKey);
  if (!version || version->type != Json::Type::Number || version->number != kSchemaVersion) {
    if (error) *error = "settings_version is not " + std::to_string(kSchemaVersion);
    return Loaded::OtherVersion;
  }
  std::map<std::string, Setting*> all;
  index(*root_, all);
  unknown_.clear();
  for (const auto& [key, value] : doc.object) {
    if (key == kVersionKey) continue;
    if (const auto it = all.find(key); it != all.end()) it->second->load(value);
    else unknown_.emplace_back(key, value);   // another version's: kept and written back
  }
  return Loaded::Applied;
}

void Store::reapply_unknown() {
  std::map<std::string, Setting*> all;
  index(*root_, all);
  std::vector<std::pair<std::string, Json>> still;
  for (auto& [key, value] : unknown_) {
    if (const auto it = all.find(key); it != all.end()) it->second->load(value);
    else still.emplace_back(std::move(key), std::move(value));
  }
  unknown_ = std::move(still);
}

std::string Store::save_text() const {
  Json doc = Json::make_object();
  Json version;
  version.type = Json::Type::Number;
  version.number = kSchemaVersion;
  doc.set(std::string(kVersionKey), version);
  // depth first, in the order declared
  std::function<void(const Setting&)> walk = [&](const Setting& s) {
    if (const auto* c = dynamic_cast<const Category*>(&s)) {
      for (const auto& k : c->children()) walk(*k);
      return;
    }
    if (std::optional<Json> v = s.value()) doc.set(s.full_path(), std::move(*v));
  };
  walk(*root_);
  for (const auto& [key, value] : unknown_)
    if (!doc.get(key)) doc.set(key, value);
  return write_json(doc);
}

void Store::batch(const std::function<void()>& changes) {
  ++batch_depth_;
  changes();
  if (--batch_depth_ == 0 && dirty_) {
    dirty_ = false;
    if (on_save) on_save();
  }
}

void Store::mark_dirty() {
  if (batch_depth_ > 0) {
    dirty_ = true;
    return;
  }
  dirty_ = false;
  if (on_save) on_save();
}

}  // namespace ck3::core::settings
