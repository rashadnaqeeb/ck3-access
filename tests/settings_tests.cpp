// core/settings.h: the settings tree and its file (after wotr-access's ModSettings).
#include <doctest/doctest.h>

#include "core/loc.h"
#include "core/map_fields.h"
#include "core/settings.h"

using namespace ck3::core;
using namespace ck3::core::settings;

namespace {
struct Tree {
  Store store;
  int saves = 0;
  Bool* role;
  Int* rate;
  Choice* mode;
  map_fields::LayoutSetting* army;
  Tree() {
    store.on_save = [this] { ++saves; };
    Category& ui = store.root().add<Category>("ui", "settings.tab.ui");
    role = &ui.add<Bool>("role", "settings.ui.role", true);
    rate = &ui.add<Int>("rate", "x", 50, 0, 100, 10);
    mode = &ui.add<Choice>("mode", "x", std::vector<Choice::Option>{{"a", "x"}, {"b", "x"}}, "a");
    army = &store.root().add<Category>("map", "settings.tab.map").add<map_fields::LayoutSetting>("army", "x");
  }
};
}  // namespace

TEST_CASE("settings: paths, defaults, and a save at every change") {
  Tree t;
  CHECK(t.role->full_path() == "ui.role");
  CHECK(t.army->full_path() == "map.army");
  CHECK(t.store.find("ui.rate") == t.rate);
  CHECK(t.store.find("ui") == nullptr);   // a category is not a value
  t.role->set(true);                       // no change, no save
  CHECK(t.saves == 0);
  t.role->set(false);
  t.rate->set(1000);                       // clamped
  t.mode->set("z");                        // not an option: ignored
  CHECK(t.saves == 2);
  CHECK(t.rate->get() == 100);
  CHECK(t.mode->get() == "a");
}

TEST_CASE("settings: the file round-trips, unknown keys kept, other versions and junk refused") {
  Tree t;
  t.role->set(false);
  t.mode->set("b");
  map_fields::Layout l = t.army->get();
  map_fields::move(l, 1, -1);
  t.army->set(l);
  const std::string text = t.store.save_text();

  Tree u;
  CHECK(u.store.load(text) == Store::Loaded::Applied);
  CHECK(!u.role->get());
  CHECK(u.mode->get() == "b");
  CHECK(u.army->get() == l);
  CHECK(u.saves == 0);   // loading is not a change

  Tree v;
  CHECK(v.store.load(R"({"settings_version": 1, "ui.role": false, "later.thing": [1, 2], "ui.rate": "loud"})") ==
        Store::Loaded::Applied);
  CHECK(!v.role->get());
  CHECK(v.rate->get() == 50);   // the wrong kind: left as it was
  CHECK(v.store.save_text().find("\"later.thing\"") != std::string::npos);

  Tree w;
  std::string error;
  CHECK(w.store.load(R"({"ui.role": false})", &error) == Store::Loaded::OtherVersion);   // the old file had none
  CHECK(w.role->get());
  CHECK(w.store.load("not json", &error) == Store::Loaded::Unreadable);
  CHECK(w.store.load("[1]") == Store::Loaded::Unreadable);
}

TEST_CASE("settings: reset goes back to the declared defaults, in one save") {
  Tree t;
  t.role->set(false);
  t.rate->set(10);
  t.saves = 0;
  t.store.batch([&] { t.store.root().reset_to_default(); });
  CHECK(t.role->get());
  CHECK(t.rate->get() == 50);
  CHECK(t.saves == 1);
  t.store.batch([&] { static_cast<Category*>(t.store.root().child("ui"))->reset_to_default(); });
  CHECK(t.saves == 1);   // nothing changed: no save
}

TEST_CASE("map fields: an item saved without its on/off is as the defaults have it") {
  Json saved;
  std::string error;
  REQUIRE(parse_json(R"([{"id": "garrison"}])", saved, error));
  const map_fields::Layout l = map_fields::from_json(saved, "map");
  CHECK(l.front().field == map_fields::Field::Garrison);
  CHECK(!l.front().on);   // the main map's default
}

TEST_CASE("settings: an action's keys are a setting: saved, loaded, reset, any change saves") {
  InputManager input;
  InputAction& pause = input.register_action("time.pause", ck3::loc::Message::raw("Pause"), InputCategory::InGame).bind(44, false, true);
  Store store;
  int saves = 0;
  store.on_save = [&] { ++saves; };
  // a grouping on the screen only: not in the name
  Category& general = store.root().add<Category>("input", "x").add<Category>("general", "x", false);
  Binding& b = general.add<Binding>(pause);
  CHECK(b.full_path() == "input.time.pause");
  CHECK(b.label() == "Pause");
  pause.clear_bindings();
  pause.bind(Chord{19, true, false, false});
  CHECK(saves == 2);
  const std::string text = store.save_text();
  CHECK(text.find("\"input.time.pause\"") != std::string::npos);
  b.reset_to_default();
  CHECK(pause.bindings() == std::vector<Chord>{Chord{44, false, true, false}});
  CHECK(saves == 3);
  CHECK(store.load(text) == Store::Loaded::Applied);
  CHECK(pause.bindings() == std::vector<Chord>{Chord{19, true, false, false}});
  CHECK(saves == 3);   // loading is not a change
  CHECK(store.load(R"({"settings_version": 1, "input.time.pause": []})") == Store::Loaded::Applied);
  CHECK(pause.bindings().empty());   // unbound on purpose stays unbound
}
