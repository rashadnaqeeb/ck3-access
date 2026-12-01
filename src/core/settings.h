#pragma once
// The mod's settings: a tree of typed settings and its file. Ported from wotr-access's src/Settings (Setting,
// CategorySetting, BoolSetting, IntSetting, ChoiceSetting, ModSettings; there ported from SayTheSpire2).
//
// Every setting is declared once, in code, with its key, the key of its label in the mod's words, its default and
// its type; the settings screen is built from the tree (app/mod_settings.cpp) and every reset goes back to the
// declared defaults. A setting's FULL PATH (the keys down the tree, dotted: "ui.role") is its name in the file, so
// the screen can be reorganised without losing what a player saved, as long as the keys stand.
//
// The file is a flat JSON object, `{"settings_version": 1, "ui.role": false, ...}`. Loading applies each saved value
// over the default; a key no setting has (a later version's, or one declared after loading) is kept and written back
// as it was. A file of another schema version is not read at all (the caller sets it aside): no migrations; bump
// kSchemaVersion when old values would break. Every change asks the host to save (Store::on_save), except inside a
// batch, which saves once at its end.
//
// Engine-free (no game type, no file I/O: the host reads and writes the text).
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/input.h"
#include "core/json.h"

namespace ck3::core::settings {

class Category;
class Store;

class Setting {
 public:
  Setting(std::string key, std::string label_key) : key_(std::move(key)), label_key_(std::move(label_key)) {}
  virtual ~Setting() = default;
  Setting(const Setting&) = delete;
  Setting& operator=(const Setting&) = delete;

  const std::string& key() const { return key_; }
  // The label in the player's language (loc::text of the label key).
  virtual std::string label() const;
  const std::string& label_key() const { return label_key_; }
  Category* parent() const { return parent_; }
  // The dotted keys from the root down: the name in the file.
  std::string full_path() const;

  // Back to the default declared with it (a category: every setting under it).
  virtual void reset_to_default() {}
  // The value to save; nullopt for a category (not saved itself).
  virtual std::optional<Json> value() const = 0;
  // A saved value, applied when it is of the right kind and allowed; anything else leaves the setting as it was.
  virtual void load(const Json& saved) = 0;

  // Not shown on the settings screen (kept and saved all the same).
  bool hidden = false;

 protected:
  // The value changed: the file is to be saved.
  void changed();

 private:
  friend class Category;
  friend class Store;
  std::string key_, label_key_;
  Category* parent_ = nullptr;
  Store* store_ = nullptr;
};

class Category : public Setting {
 public:
  // `in_path` false: a grouping on the screen only, not part of its settings' names in the file (wotr-access's
  // IncludeInPath), so the screen can be regrouped without losing what a player saved.
  Category(std::string key, std::string label_key, bool in_path = true)
      : Setting(std::move(key), std::move(label_key)), in_path_(in_path) {}
  bool in_path() const { return in_path_; }
  // Adds a child and returns it: `auto& role = ui.add<Bool>("role", "settings.ui.role", true);`.
  template <class T, class... Args>
  T& add(Args&&... args) {
    auto child = std::make_unique<T>(std::forward<Args>(args)...);
    T& out = *child;
    adopt(std::move(child));
    return out;
  }
  const std::vector<std::unique_ptr<Setting>>& children() const { return children_; }
  Setting* child(std::string_view key) const;
  template <class T>
  T* get(std::string_view key) const { return dynamic_cast<T*>(child(key)); }

  void reset_to_default() override;
  std::optional<Json> value() const override { return std::nullopt; }
  void load(const Json&) override {}

 private:
  void adopt(std::unique_ptr<Setting> child);
  std::vector<std::unique_ptr<Setting>> children_;
  bool in_path_ = true;
};

class Bool : public Setting {
 public:
  Bool(std::string key, std::string label_key, bool fallback = true)
      : Setting(std::move(key), std::move(label_key)), default_(fallback), value_(fallback) {}
  bool get() const { return value_; }
  bool fallback() const { return default_; }
  void set(bool v);
  void reset_to_default() override { set(default_); }
  std::optional<Json> value() const override;
  void load(const Json& saved) override;

 private:
  bool default_, value_;
};

// A whole number between `min` and `max`, stepped by `step` (a slider).
class Int : public Setting {
 public:
  Int(std::string key, std::string label_key, int fallback, int min, int max, int step = 1)
      : Setting(std::move(key), std::move(label_key)), default_(fallback), value_(fallback), min_(min), max_(max), step_(step) {}
  int get() const { return value_; }
  int step() const { return step_; }
  void set(int v);   // clamped
  void reset_to_default() override { set(default_); }
  std::optional<Json> value() const override;
  void load(const Json& saved) override;

 private:
  int default_, value_, min_, max_, step_;
};

// One of a fixed list of options, saved by the option's id (a dropdown).
class Choice : public Setting {
 public:
  struct Option {
    std::string id, label_key;
  };
  Choice(std::string key, std::string label_key, std::vector<Option> options, std::string fallback)
      : Setting(std::move(key), std::move(label_key)), options_(std::move(options)), default_(fallback), value_(std::move(fallback)) {}
  const std::vector<Option>& options() const { return options_; }
  const std::string& get() const { return value_; }
  int index() const;   // of the option chosen, or -1
  void set(const std::string& id);   // an id not among the options is ignored
  void reset_to_default() override { set(default_); }
  std::optional<Json> value() const override { return Json::make_string(value_); }
  void load(const Json& saved) override;

 private:
  std::vector<Option> options_;
  std::string default_, value_;
};

// An input action's keys (core/input.h) as a setting (wotr-access's BindingSetting): saved as its chords
// (Chord::serialize), loaded by replacing them; the defaults are the chords it had when the setting was made, which
// is after registration and before the file is loaded. Any change of its keys, from anywhere, saves.
class Binding : public Setting {
 public:
  // The action must outlive the setting (the tree is dropped before the input manager).
  // Its label is the action's own (InputAction::label).
  explicit Binding(InputAction& action);
  ~Binding() override;
  std::string label() const override { return action_.label().resolve(); }
  InputAction& action() const { return action_; }
  void reset_to_default() override;
  std::optional<Json> value() const override;
  void load(const Json& saved) override;

 private:
  InputAction& action_;
  std::vector<Chord> defaults_;
  bool loading_ = false;
};

class Store {
 public:
  static constexpr int kSchemaVersion = 1;
  static constexpr std::string_view kVersionKey = "settings_version";

  Store();
  // The tree; declare the settings under it, then load().
  Category& root() { return *root_; }
  // The setting at a full path ("ui.role"), or null.
  Setting* find(std::string_view path) const;

  enum class Loaded { Applied, Unreadable, OtherVersion };
  // Applies a saved file's text. Unreadable (not JSON, not an object) and OtherVersion change nothing: the caller
  // sets the file aside so it is not overwritten blindly.
  Loaded load(std::string_view text, std::string* error = nullptr);
  // A key saved by a setting declared after load() (none yet): applied now if it is kept as unknown.
  void reapply_unknown();
  // The file's text: the version, every setting in the tree's order, then the unknown keys as they were.
  std::string save_text() const;

  // Called when the file is to be written (the host writes save_text()).
  std::function<void()> on_save;
  // Many changes, one save at the end (the Reset buttons).
  void batch(const std::function<void()>& changes);
  void mark_dirty();

 private:
  void index(const Setting& s, std::map<std::string, Setting*>& out) const;
  std::unique_ptr<Category> root_;
  std::vector<std::pair<std::string, Json>> unknown_;
  int batch_depth_ = 0;
  bool dirty_ = false;
};

}  // namespace ck3::core::settings
