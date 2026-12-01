// The control library, tables, the option list and the tooltip reader, driven through a real ScreenManager and
// GraphNavigator the way the game host drives them.
#include <unordered_set>
#include <doctest/doctest.h>
#include <memory>
#include <string>
#include <vector>
#include "core/controls.h"
#include "core/graph_announcer.h"
#include "core/graph_builder.h"
#include "core/graph_sheet.h"
#include "core/navigator.h"
#include "core/overlay_screens.h"
#include "core/screen.h"
#include "core/text_entry.h"

using namespace ck3::core;

namespace {
ControlId id(const std::string& s) { return ControlId::structural(Key(s)); }

struct Host {
  std::vector<std::string> spoken;
  std::vector<bool> interrupting;   // for each line the navigator spoke since the last act(): did it interrupt?
  int frame = 0;
  ScreenManager screens;
  GraphNavigator nav{NavigatorHost{[this](std::string_view t, bool i) { spoken.emplace_back(t); interrupting.push_back(i); },
                                   {}, [] { return true; },
                                   [this] { return frame; }, {}, {}}};
  decltype(GraphAnnouncer::position_text) saved_position = GraphAnnouncer::position_text;
  decltype(GraphAnnouncer::expanded_state_text) saved_expanded = GraphAnnouncer::expanded_state_text;
  Host() {
    controls::install_announcer_wording();
    Screen::set_host([this](std::string_view t) { spoken.emplace_back(t); }, [this](Screen* s) { nav.screen_closed(s); });
    screens.set_navigator([this](Screen* s) { nav.attach(s); }, [this] { nav.ensure_focus(); });
  }
  ~Host() {
    Screen::set_host({}, {});
    Screen::drain_retired();
    GraphAnnouncer::position_text = saved_position;
    GraphAnnouncer::expanded_state_text = saved_expanded;
  }
  void tick() { frame += 100; screens.tick(); }
  // Presses an action, runs a frame, returns everything spoken, joined with " | ".
  std::string act(std::string_view key) {
    spoken.clear();
    interrupting.clear();
    nav.on_action(key);
    tick();
    std::string all;
    for (const std::string& s : spoken) all += (all.empty() ? "" : " | ") + s;
    return all;
  }
};

struct Menu : Screen {
  bool music = false, locked = true;
  int volume = 5, language = 1, clicks = 0;
  std::vector<std::string> languages{"English", "French", "German"};
  std::string_view key() const override { return "menu"; }
  bool is_active() override { return true; }
  std::string screen_name() const override { return "Settings"; }
  void build(GraphBuilder& b) override {
    b.begin_stop("items");
    b.add_item(id("play"), controls::button([] { return std::string("Play"); }, [this] { ++clicks; }));
    b.add_item(id("locked"), controls::button([] { return std::string("Ironman"); }, [this] { ++clicks; }, [this] { return !locked; }));
    b.add_item(id("music"), controls::toggle([] { return std::string("Music"); }, [this] { return music; }, [this] { music = !music; }));
    b.add_item(id("volume"), controls::slider([] { return std::string("Volume"); }, [this] { return std::to_string(volume); },
                                               [this](int sign, bool) { volume += sign; }));
    b.add_item(id("language"), controls::dropdown([] { return std::string("Language"); }, [this] { return languages[(size_t)language]; },
                                                   [this] { ChoiceScreen::open(*this, "Language", languages, language, [this](int i) { language = i; }); }));
  }
};
}  // namespace

TEST_CASE("controls read as label, role, value, state, position") {
  Host h;
  auto* menu = new Menu;
  h.screens.register_screen(std::unique_ptr<Screen>(menu));
  h.spoken.clear();
  h.tick();
  REQUIRE(h.spoken.size() == 2);
  CHECK(h.spoken[0] == "Settings");
  CHECK(h.spoken[1] == "Play, button, 1 of 5");
  CHECK(h.act(ui_actions::Activate) == "");
  CHECK(menu->clicks == 1);
  CHECK(h.act(ui_actions::Down) == "Ironman, button, disabled, 2 of 5");
  h.act(ui_actions::Activate);
  CHECK(menu->clicks == 1);                                   // a disabled button swallows Enter
  CHECK(h.act(ui_actions::Down) == "Music, toggle, off, 3 of 5");
  CHECK(h.act(ui_actions::Activate) == "on");                 // the new state at once, and only once
  CHECK(h.act(ui_actions::Down) == "Volume, slider, 5, 4 of 5");
  CHECK(h.act(ui_actions::Right) == "6");
  CHECK(h.act(ui_actions::Left) == "5");
  CHECK(h.act(ui_actions::Down) == "Language, combo box, French, 5 of 5");
}

// A game that only shows a change a frame after the key that made it (bound data): reading the value at once would
// read the old one.
struct Lagging : Screen {
  int real = 5, shown = 5;
  bool real_tab = false, shown_tab = false;
  std::string_view key() const override { return "lagging"; }
  bool is_active() override { return true; }
  void build(GraphBuilder& b) override {
    b.begin_stop("items");
    b.add_item(id("volume"), controls::slider([] { return std::string("Volume"); }, [this] { return std::to_string(shown); },
                                               [this](int sign, bool) { real += sign; }, {}, {}, {}, {}, true));
    b.add_item(id("audio"), controls::tab([] { return std::string("Audio"); }, [this] { return shown_tab; },
                                           [this] { real_tab = true; }, false));
  }
};

TEST_CASE("a value that settles a frame after the key is spoken when it arrives: a slider's interrupting, a tab's selection") {
  Host h;
  auto* screen = new Lagging;
  h.screens.register_screen(std::unique_ptr<Screen>(screen));
  h.tick();
  CHECK(h.act(ui_actions::Right) == "");   // the step is made, the old value is not read back
  CHECK(screen->real == 6);
  screen->shown = screen->real;            // the game catches up
  h.spoken.clear();
  h.interrupting.clear();
  h.tick();
  REQUIRE(h.spoken.size() == 1);
  CHECK(h.spoken[0] == "6");
  CHECK(h.interrupting[0]);                // a held key must not queue every value on the way
  h.spoken.clear();
  h.tick();
  CHECK(h.spoken.empty());                 // said once

  CHECK(h.act(ui_actions::Down) == "Audio, tab, 2 of 2");
  CHECK(h.act(ui_actions::Activate) == "");
  screen->shown_tab = screen->real_tab;
  h.spoken.clear();
  h.interrupting.clear();
  h.tick();
  REQUIRE(h.spoken.size() == 1);
  CHECK(h.spoken[0] == "selected");
  CHECK_FALSE(h.interrupting[0]);
}

TEST_CASE("a control's description is read last, after its position") {
  struct Described : Screen {
    std::string_view key() const override { return "described"; }
    bool is_active() override { return true; }
    void build(GraphBuilder& b) override {
      b.begin_stop("items");
      b.add_item(id("volume"), controls::slider([] { return std::string("Volume"); }, [] { return std::string("5"); },
                                                 [](int, bool) {}, {}, [] { return std::string("How loud the game is."); }));
      auto play = controls::button([] { return std::string("Play"); }, [] {});
      play->announcements.push_back(controls::tooltip_part([] { return std::string("Starts the game."); }));
      b.add_item(id("play"), play);
    }
  };
  Host h;
  h.screens.register_screen(std::make_unique<Described>());
  h.spoken.clear();
  h.tick();
  REQUIRE(h.spoken.size() == 1);
  CHECK(h.spoken[0] == "Volume, slider, 5, 1 of 2, How loud the game is.");
  CHECK(h.act(ui_actions::Down) == "Play, button, 2 of 2, Starts the game.");
}

TEST_CASE("a dropdown opens its list on the current option; picking closes it and the new value is announced") {
  Host h;
  auto* menu = new Menu;
  h.screens.register_screen(std::unique_ptr<Screen>(menu));
  h.tick();
  h.act(ui_actions::End);
  CHECK(h.act(ui_actions::Activate) == "Language | French, radio button, selected, 2 of 3");
  CHECK(h.act(ui_actions::Down) == "German, radio button, 3 of 3");
  // Enter picks, the list closes itself from inside its own action, and focus is back on the dropdown.
  std::string after = h.act(ui_actions::Activate);
  CHECK(menu->language == 2);
  CHECK(menu->active_child() == nullptr);
  CHECK(after.find("Language, combo box, German") != std::string::npos);
  // Back closes without changing anything.
  h.act(ui_actions::Activate);
  REQUIRE(menu->active_child() != nullptr);
  h.act(ui_actions::Up);
  h.act(ui_actions::Back);
  CHECK(menu->active_child() == nullptr);
  CHECK(menu->language == 2);
}

TEST_CASE("an option list can say what each option does, after the option") {
  Host h;
  auto* menu = new Menu;
  h.screens.register_screen(std::unique_ptr<Screen>(menu));
  h.tick();
  ChoiceScreen::open(*menu, "Difficulty", {"Easy", "Normal"}, 1, [](int) {}, {}, {"You get bonuses.", ""});
  h.tick();
  CHECK(h.act(ui_actions::Up) == "Easy, radio button, 1 of 2, You get bonuses.");
  CHECK(h.act(ui_actions::Down) == "Normal, radio button, selected, 2 of 2");
}

TEST_CASE("a text field reads its content, or blank") {
  std::string name;
  int edits = 0;
  auto field = controls::text_field([] { return std::string("Save preset as"); }, [&name] { return name; }, [&edits] { ++edits; });
  Host h;   // the role words
  GraphNode node(ControlId::structural(Key("field")), field);
  CHECK(GraphAnnouncer::compose_full(&node).value_or("") == "Save preset as, edit, blank");
  name = "Hard mode";
  CHECK(GraphAnnouncer::compose_full(&node).value_or("") == "Save preset as, edit, Hard mode");
  field->on_activate();
  CHECK(edits == 1);
}

TEST_CASE("typing into a text field: silent for a typed character, the character alone for a deletion") {
  namespace entry = ck3::core::text_entry;
  CHECK(entry::change("Har", "Hard").empty());           // typed: the screen reader echoes it
  CHECK(entry::change("Hard", "Har") == "d");
  CHECK(entry::change("Hard", "Hard ").empty());
  CHECK(entry::change("Hard ", "Hard") == "space");
  CHECK(entry::change("Hrd", "Hard").empty());            // typed in the middle
  CHECK(entry::change("Hxyz", "Ha").empty());             // typed over a selection
  CHECK(entry::change("Hard", "Hd") == "ar");             // a selection deleted
  CHECK(entry::change("", "Königin") == "Königin");       // pasted
  CHECK(entry::change("Köni", "Kön") == "i");
  CHECK(entry::change("Kö", "K") == "ö");                 // a character of two bytes is one character
  CHECK(entry::change("王", "王国").empty());
  CHECK(entry::change("王", "王国家") == "国家");
  CHECK(entry::change("same", "same").empty());
  CHECK(entry::at_caret("Kö n", 1) == "ö");
  CHECK(entry::at_caret("Kö n", 2) == "space");
  CHECK(entry::at_caret("Kö n", 4) == "blank");
}

namespace {
struct Claims : Screen {
  struct Claim { std::string who, title, strength; };
  std::vector<Claim> claims{{"Matilda", "Tuscany", "strong"}, {"Robert", "Apulia", ""}, {"Sancho", "Navarre", "weak"}};
  std::string picked, sorted, revealed;
  bool with_headings = false;
  std::string_view key() const override { return "claims"; }
  bool is_active() override { return true; }
  void build(GraphBuilder& b) override {
    b.begin_stop("table");
    if (with_headings) b.add_item(ControlId::structural(Key("filter")), controls::button([] { return std::string("Filters"); }, [] {}));
    GraphSheet sheet(b, "claims:");
    sheet.region("Claimants", {"Title", "Strength"});
    if (with_headings)
      sheet.headings({controls::button([] { return std::string("Claimant"); }, [this] { sorted = "Claimant"; }),
                      controls::button([] { return std::string("Title"); }, [this] { sorted = "Title"; }),
                      controls::text([] { return std::string("Strength"); })});
    for (Claim& c : claims) {
      Claim* p = &c;
      auto primary = controls::button([p] { return p->who; }, [this, p] { picked = p->who; });
      primary->on_reveal = [this, p] { revealed = p->who; };
      sheet.row(primary, p, {[p] { return p->title; }, [p] { return p->strength; }});
    }
    sheet.finish();
  }
};
}  // namespace

TEST_CASE("a table: rows down the first column, cells across with their header, the row named off the first column") {
  Host h;
  auto* claims = new Claims;
  h.screens.register_screen(std::unique_ptr<Screen>(claims));
  h.spoken.clear();
  h.tick();
  CHECK(h.spoken.back() == "Claimants, table, Matilda, button");
  CHECK(h.act(ui_actions::Right) == "Title, Tuscany");
  CHECK(h.act(ui_actions::Right) == "Strength, strong");
  CHECK(h.act(ui_actions::Down) == "Robert, blank");          // the column is kept; the row is named
  CHECK(h.act(ui_actions::Left) == "Title, Apulia");
  h.act(ui_actions::Activate);                                // any cell answers Enter as its row
  CHECK(claims->picked == "Robert");
  CHECK(h.act(ui_actions::Left) == "Robert, button");
  CHECK(h.act(ui_actions::Down) == "Sancho, button");
  // The focused row vanishes: focus lands on a neighbouring row and says so.
  claims->claims.pop_back();
  h.spoken.clear();
  h.tick();
  REQUIRE(!h.spoken.empty());
  CHECK(h.spoken.back() == "Robert, button");
}

TEST_CASE("a table's headings: Up from the first row, Enter sorts, no header labels along them, not searched") {
  Host h;
  auto* claims = new Claims;
  claims->with_headings = true;
  h.screens.register_screen(std::unique_ptr<Screen>(claims));
  h.tick();
  CHECK(h.spoken.back() == "Filters, button");
  CHECK(h.act(ui_actions::Down) == "Claimants, table, Claimant, button");   // the headings come first
  CHECK(h.act(ui_actions::Right) == "Title, button");                 // the heading says itself, no label
  CHECK(h.act(ui_actions::Up) == "Filters, button");                  // out of the table from any heading
  CHECK(h.act(ui_actions::Down) == "Claimants, table, Claimant, button");
  h.act(ui_actions::Right);
  h.act(ui_actions::Activate);
  CHECK(claims->sorted == "Title");
  CHECK(h.act(ui_actions::Right) == "Strength");
  h.act(ui_actions::Activate);                                         // a heading without a sort does nothing
  CHECK(claims->sorted == "Title");
  CHECK(claims->picked.empty());
  CHECK(h.act(ui_actions::Down) == "Matilda, strong");                // into the rows, the column kept
  CHECK(h.act(ui_actions::Up) == "Strength");                          // back up: the heading alone
  h.act(ui_actions::Left);
  h.act(ui_actions::Left);
  CHECK(h.act(ui_actions::Down) == "Matilda, button");
}

TEST_CASE("type-ahead from a table's row finds rows only, not the controls above the table") {
  Host h;
  auto* claims = new Claims;
  claims->with_headings = true;
  h.screens.register_screen(std::unique_ptr<Screen>(claims));
  h.tick();
  h.act(ui_actions::Down);
  h.act(ui_actions::Down);   // Matilda
  TypeaheadInput in;
  in.dt = 0.016;
  h.nav.tick_typeahead(in);
  in.typed = u"r";           // a row's name
  h.spoken.clear();
  h.nav.tick_typeahead(in);
  REQUIRE(!h.spoken.empty());
  CHECK(h.spoken.back().find("Robert") != std::string::npos);
  in.typed = u"";
  in.escape_pressed = true;  // clears the search
  h.nav.tick_typeahead(in);
  in.escape_pressed = false;
  in.typed = u"f";           // "Filters" is above the table: no match from a row
  h.spoken.clear();
  h.nav.tick_typeahead(in);
  REQUIRE(!h.spoken.empty());
  CHECK(h.spoken.back().find("Filters") == std::string::npos);
}

namespace {
struct Page : Screen {
  int clicked = 0;
  std::string_view key() const override { return "page"; }
  bool is_active() override { return true; }
  static std::shared_ptr<TooltipDoc> concept_doc() {
    auto d = std::make_shared<TooltipDoc>();
    d->rows.push_back({"Prestige", 1, {}, true});
    d->rows.push_back({"A measure of fame.\nSpent on decisions.", 0, {}, false});
    return d;
  }
  void build(GraphBuilder& b) override {
    b.begin_stop("items");
    b.add_item(id("levy"), controls::text([] { return std::string("Levies 1200"); }, [this] {
      TooltipDoc d;
      d.rows.push_back({"Levies", 1, {}, true});
      d.rows.push_back({"Costs Prestige and Gold", 0, {{"Prestige", [] { return concept_doc(); }}, {"Gold", [] { return std::shared_ptr<TooltipDoc>(); }}}, false});
      d.rows.push_back({"Raised from holdings", 0, {{"holdings", [] { return concept_doc(); }}}, false});
      d.rows.push_back({"Holder: Earl Ormond", 0, {}, false, [this](Screen&) { ++clicked; }});
      TooltipScreen::open(*this, std::move(d));
    }));
    b.add_item(id("bare"), controls::text([] { return std::string("Nameless"); }, [this] {
      TooltipDoc d;
      d.rows.push_back({"Nameless", 0, {}, true});
      TooltipScreen::open(*this, std::move(d));
    }));
  }
};
}  // namespace

TEST_CASE("the tooltip reader: rows to arrow through, links to follow, Back steps out one level at a time") {
  Host h;
  auto* page = new Page;
  h.screens.register_screen(std::unique_ptr<Screen>(page));
  h.tick();
  CHECK(h.act(ui_actions::Tooltip) == "Levies, heading level 1, 1 of 4");
  CHECK(h.act(ui_actions::Tooltip) == "No tooltip");                         // a row with nothing to follow
  CHECK(h.act(ui_actions::Down) == "Costs Prestige and Gold, 2 of 4");
  // two targets: the chooser, each entry read with its page summarized after it
  CHECK(h.act(ui_actions::Tooltip) == "Tooltips, Prestige, button, 1 of 2, A measure of fame. Spent on decisions.");
  CHECK(h.act(ui_actions::Activate) == "Prestige, heading level 1, 1 of 3");
  CHECK(h.act(ui_actions::Down) == "A measure of fame., 2 of 3");            // multi-line text is one row per line
  CHECK(h.act(ui_actions::Down) == "Spent on decisions., 3 of 3");
  // back on the chooser, read as an entry
  CHECK(h.act(ui_actions::Back) == "Tooltips, Prestige, button, 1 of 2, A measure of fame. Spent on decisions.");
  CHECK(h.act(ui_actions::Down) == "Gold, button, 2 of 2");                 // a page with nothing: nothing after
  CHECK(h.act(ui_actions::Activate) == "No tooltip");                        // a link that leads nowhere says so
  h.act(ui_actions::Up);
  CHECK(h.act(ui_actions::Tooltip) == "Prestige, heading level 1, 1 of 3");  // Space on an entry opens it too
  h.act(ui_actions::Back);
  h.act(ui_actions::Down);
  CHECK(h.act(ui_actions::Back) == "Costs Prestige and Gold, 2 of 4");       // back on the first page, same row
  h.act(ui_actions::Down);
  CHECK(h.act(ui_actions::Tooltip) == "Prestige, heading level 1, 1 of 3");  // a single target opens directly
  h.act(ui_actions::Back);
  CHECK(h.act(ui_actions::Down) == "Holder: Earl Ormond, 4 of 4");
  h.act(ui_actions::Activate);                                               // Enter clicks the row's words
  CHECK(page->clicked == 1);
  CHECK(h.act(ui_actions::Back) == "Levies 1200, 1 of 2");                   // out of the reader, where we were
  CHECK(page->active_child() == nullptr);
  h.act(ui_actions::Down);
  CHECK(h.act(ui_actions::Tooltip) == "Nameless, 1 of 2");
  CHECK(h.act(ui_actions::Down) == "No tooltip information., 2 of 2");       // only a name: say so
}

namespace {
struct Grouped : Screen {
  std::unordered_set<ControlId> open;
  std::string_view key() const override { return "grouped"; }
  bool is_active() override { return true; }
  void build(GraphBuilder& b) override {
    b.begin_stop("s");
    auto header = controls::group([] { return std::string("Traits"); });
    b.begin_group(ControlId::structural(Key("traits")), header, open.count(ControlId::structural(Key("traits"))) != 0);
    b.add_label(ControlId::structural(Key("brave")), [] { return std::string("Brave"); });
    b.end_group();
    header->on_expand = [this] { open.insert(ControlId::structural(Key("traits"))); };
    header->on_collapse = [this] { open.erase(ControlId::structural(Key("traits"))); };
  }
};
}  // namespace

TEST_CASE("Enter on a group opens it, and again closes it") {
  Host h;
  auto* screen = new Grouped;
  h.screens.register_screen(std::unique_ptr<Screen>(screen));
  h.tick();
  CHECK(h.act(ui_actions::Activate) == "Traits, expanded");
  CHECK(h.act(ui_actions::Down) == "Brave");
  h.act(ui_actions::Up);
  CHECK(h.act(ui_actions::Activate) == "Traits, collapsed");
}

namespace {
// A window the game empties after Back, a moment before it closes: its rows go, focus slides to what is left.
struct Closing : Screen {
  bool emptied = false;
  bool open = true;
  std::string_view key() const override { return "closing"; }
  bool is_active() override { return open; }
  std::vector<ScreenAction> actions() override {
    return {{std::string(action_ids::Back), [this] { emptied = true; }}};
  }
  void build(GraphBuilder& b) override {
    b.begin_stop("s");
    b.add_item(ControlId::structural(Key("head")), controls::button([] { return std::string("Name"); }, [] {}));
    if (!emptied)
      b.add_item(ControlId::structural(Key("row")), controls::button([] { return std::string("Agnes"); }, [] {}));
  }
};
}  // namespace

TEST_CASE("after Back, a landing the screen did not ask for is not spoken until the next key") {
  Host h;
  auto* screen = new Closing;
  h.screens.register_screen(std::unique_ptr<Screen>(screen));
  h.tick();
  h.act(ui_actions::Down);
  CHECK(h.act(ui_actions::Back).empty());              // the row vanished: no "Name, button" while the game closes
  screen->emptied = false;                              // the window stayed after all: the next key is heard
  CHECK(h.act(ui_actions::Down) == "Agnes, button, 2 of 2");
}

TEST_CASE("a screen closed after Back and opened again is heard at once") {
  Host h;
  auto* screen = new Closing;
  h.screens.register_screen(std::unique_ptr<Screen>(screen));
  h.tick();
  h.act(ui_actions::Back);
  screen->open = false;                                 // the game closed it
  h.tick();
  screen->open = true;                                  // and opened it again (F1 twice): its landing is read
  screen->emptied = false;
  h.spoken.clear();
  h.tick();
  bool heard = false;
  for (const std::string& s : h.spoken) heard = heard || s.find("Name, button") != std::string::npos;
  CHECK(heard);
}

namespace {
// A stop hidden while a list shows (the character window's tabs under a full list): the screen takes Tab, closes the
// list, and moves focus to the stop once it is back.
struct Hiding : Screen {
  bool list = true;
  bool want_tabs = false;
  std::string_view key() const override { return "hiding"; }
  bool is_active() override { return true; }
  bool before_tab(int step) override {
    if (!list || step < 0) return false;
    list = false;
    want_tabs = true;
    return true;
  }
  void build(GraphBuilder& b) override {
    b.begin_stop("realm");
    b.add_label(ControlId::structural(Key("claims")), [] { return std::string("Claims"); });
    if (!list) {
      b.begin_stop("tabs");
      b.add_label(ControlId::structural(Key("family")), [] { return std::string("Family"); });
    }
    b.begin_stop("actions");
    b.add_label(ControlId::structural(Key("close")), [] { return std::string("Close"); });
  }
};
}  // namespace

TEST_CASE("a screen that takes Tab moves focus itself, and nothing is said for the key") {
  Host h;
  auto* screen = new Hiding;
  h.screens.register_screen(std::unique_ptr<Screen>(screen));
  h.tick();
  CHECK(h.act(ui_actions::Next).empty());   // not "Close": the tabs were hidden, the screen took the key
  CHECK(screen->want_tabs);
  h.nav.focus_stop(Key("tabs"));
  h.spoken.clear();
  h.tick();
  REQUIRE(!h.spoken.empty());
  CHECK(h.spoken.back().find("Family") != std::string::npos);
  screen->list = true;   // the list again; Shift+Tab is not taken
  CHECK(h.act(ui_actions::Prev).find("Claims") != std::string::npos);
}

namespace {
// A tab bar over the chosen tab's content: coming up from the content lands on the chosen tab.
struct TabBar : Screen {
  std::string_view key() const override { return "tabbar"; }
  bool is_active() override { return true; }
  void build(GraphBuilder& b) override {
    b.begin_stop("tabs");
    b.start_row(Key("bar"));
    b.add_item(ControlId::structural(Key("family")), controls::tab([] { return std::string("Family"); }, [] { return false; }, [] {}));
    b.add_item(ControlId::structural(Key("relations")), controls::tab([] { return std::string("Relationships"); }, [] { return true; }, [] {}));
    b.end_row();
    b.add_item(ControlId::structural(Key("friend")), controls::button([] { return std::string("Agnes"); }, [] {}));
  }
};
}  // namespace

TEST_CASE("up into a tab bar lands on the chosen tab") {
  Host h;
  h.screens.register_screen(std::make_unique<TabBar>());
  h.tick();
  CHECK(h.act(ui_actions::Down).find("Agnes") != std::string::npos);
  CHECK(h.act(ui_actions::Up).find("Relationships") != std::string::npos);
}

namespace {
// Memories' stop: three rows, a named list, three rows. The rows above and below are counted each among themselves.
struct ThreeParts : Screen {
  std::string_view key() const override { return "threeparts"; }
  bool is_active() override { return true; }
  void build(GraphBuilder& b) override {
    b.begin_stop("s");
    b.push_level("top");
    for (const char* n : {"Text", "Murchad", "Sort"}) b.add_label(ControlId::structural(Key(n)), [n] { return std::string(n); });
    b.pop_context();
    b.push_context("Your Memories");
    for (const char* n : {"Love", "Rivals"}) b.add_label(ControlId::structural(Key(n)), [n] { return std::string(n); });
    b.pop_context();
    b.push_level("bottom");
    for (const char* n : {"Copy", "Pin", "Close"}) b.add_label(ControlId::structural(Key(n)), [n] { return std::string(n); });
    b.pop_context();
  }
};
}  // namespace

TEST_CASE("a silent level counts its rows among themselves and says nothing") {
  Host h;
  h.screens.register_screen(std::make_unique<ThreeParts>());
  h.tick();
  CHECK(h.act(ui_actions::Down) == "Murchad, 2 of 3");
  h.act(ui_actions::Down);
  CHECK(h.act(ui_actions::Down) == "Your Memories, Love, 1 of 2");
  h.act(ui_actions::Down);
  CHECK(h.act(ui_actions::Down) == "Copy, 1 of 3");
  CHECK(h.act(ui_actions::Up) == "Your Memories, Rivals, 2 of 2");
}

TEST_CASE("a table's cells bring their row into view: on_reveal is the row's, from any column") {
  Host h;
  auto* claims = new Claims;
  h.screens.register_screen(std::unique_ptr<Screen>(claims));
  h.tick();
  CHECK(h.nav.reveal_focused());
  CHECK(claims->revealed == "Matilda");
  h.act(ui_actions::Right);
  h.act(ui_actions::Down);   // Robert's title
  CHECK(h.nav.reveal_focused());
  CHECK(claims->revealed == "Robert");
}

TEST_CASE("a node with nothing to reveal says so") {
  Host h;
  struct One : Screen {
    std::string_view key() const override { return "one"; }
    bool is_active() override { return true; }
    void build(GraphBuilder& b) override {
      b.begin_stop("s");
      b.add_item(ControlId::structural(Key("x")), controls::text([] { return std::string("x"); }));
    }
  };
  h.screens.register_screen(std::make_unique<One>());
  h.tick();
  CHECK_FALSE(h.nav.reveal_focused());
}

// CK3 addition (after wotr-access's ModBinding): a key binding row says its keys, live; Enter changes, Backspace more.
TEST_CASE("a key binding reads its keys; Enter and Backspace are its own") {
  struct Keys : Screen {
    std::string keys = "Shift+Space";
    int changes = 0, more = 0;
    std::string_view key() const override { return "keys"; }
    bool is_active() override { return true; }
    void build(GraphBuilder& b) override {
      b.begin_stop("items");
      b.add_item(id("pause"), controls::key_binding([] { return std::string("Pause"); }, [this] { return keys; },
                                                    [this] { ++changes; }, [this] { ++more; }));
    }
  };
  Host h;
  auto* s = new Keys;
  h.screens.register_screen(std::unique_ptr<Screen>(s));
  h.spoken.clear();
  h.tick();
  REQUIRE(!h.spoken.empty());
  CHECK(h.spoken.back() == "Pause, key binding, Shift+Space");
  h.act(ui_actions::Activate);
  h.act(ui_actions::Secondary);
  CHECK(s->changes == 1);
  CHECK(s->more == 1);
  s->keys = "Ctrl+P";
  CHECK(h.act(ui_actions::Activate) == "Ctrl+P");   // the live value, when it changes under focus
}
