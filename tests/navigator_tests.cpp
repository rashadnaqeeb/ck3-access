// GraphNavigator through a real Screen. The edge of a list is silent, as in wotr-access.
#include <doctest/doctest.h>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>
#include "core/graph_builder.h"
#include "core/navigator.h"
#include "core/screen.h"

using namespace ck3::core;

namespace {
ControlId id(const char* s) { return ControlId::structural(s); }
std::shared_ptr<NodeVtable> vt(std::string label) {
  auto v = std::make_shared<NodeVtable>();
  v->announcements = {NodeAnnouncement([label] { return label; }, false, announcement_kinds::kLabel)};
  return v;
}

struct ListScreen : Screen {
  bool row = false;
  std::string_view key() const override { return "list"; }
  bool is_active() override { return true; }
  std::string screen_name() const override { return "list"; }
  void build(GraphBuilder& b) override {
    b.begin_stop("items");
    if (row) b.start_row("items");
    b.add_item(id("a"), vt("a"));
    b.add_item(id("b"), vt("b"));
    b.add_item(id("c"), vt("c"));
    if (row) b.end_row();
  }
};

struct Harness {
  std::vector<std::string> spoken;
  int frame = 0;
  ListScreen screen;
  GraphNavigator nav{NavigatorHost{[this](std::string_view t, bool) { spoken.emplace_back(t); }, {}, [] { return true; }, [this] { return frame; }, {}, {}}};
  Harness() { nav.attach(&screen); nav.ensure_focus(); }
  std::string act(std::string_view key) { spoken.clear(); nav.on_action(key); return spoken.empty() ? std::string() : spoken.back(); }
};
}  // namespace

TEST_CASE("vertical list: the edges are silent; Home and End run to the ends; Left/Right say nothing") {
  Harness h;
  CHECK(h.spoken.back().find("a") != std::string::npos);
  CHECK(h.act(ui_actions::Up) == "");         // already at the top
  CHECK(h.act(ui_actions::Down) == "b");
  CHECK(h.act(ui_actions::Down) == "c");
  CHECK(h.act(ui_actions::Down) == "");       // bottom
  CHECK(h.act(ui_actions::Left) == "");
  CHECK(h.act(ui_actions::Right) == "");
  CHECK(h.act(ui_actions::End) == "");        // already there
  CHECK(h.act(ui_actions::Home) == "a");
  CHECK(h.act(ui_actions::Home) == "");
  CHECK(h.act(ui_actions::End) == "c");
}

TEST_CASE("row: Left/Right move and stop silently at the ends, Up/Down say nothing") {
  Harness h;
  h.screen.row = true;
  h.nav.attach(&h.screen);   // content changed: rebuild as a row
  h.frame += 100; h.nav.ensure_focus();
  CHECK(h.act(ui_actions::Left) == "");
  CHECK(h.act(ui_actions::Right) == "b");
  CHECK(h.act(ui_actions::Right) == "c");
  CHECK(h.act(ui_actions::Right) == "");
  CHECK(h.act(ui_actions::Up) == "");
  CHECK(h.act(ui_actions::Down) == "");
}

TEST_CASE("the tooltip key runs the control's tooltip action, or says there is none") {
  struct TipScreen : Screen {
    int opened = 0;
    std::string_view key() const override { return "tips"; }
    bool is_active() override { return true; }
    void build(GraphBuilder& b) override {
      b.begin_stop("items");
      auto a = vt("sword"); a->on_tooltip = [this] { ++opened; };
      b.add_item(id("a"), a);
      b.add_item(id("b"), vt("bare"));
    }
  };
  std::vector<std::string> spoken; int frame = 0;
  TipScreen screen;
  GraphNavigator nav{NavigatorHost{[&](std::string_view t, bool) { spoken.emplace_back(t); }, {}, [] { return true; }, [&] { return frame; }, {}, {}}};
  nav.attach(&screen); nav.ensure_focus();
  spoken.clear();
  CHECK(nav.on_action(ui_actions::Tooltip));
  CHECK(screen.opened == 1);
  CHECK(spoken.empty());
  nav.on_action(ui_actions::Down);
  spoken.clear();
  CHECK(nav.on_action(ui_actions::Tooltip));
  REQUIRE(spoken.size() == 1);
  CHECK(spoken.back() == "No tooltip");
}

TEST_CASE("a screen's declared initial stop takes the first focus") {
  struct TwoStops : Screen {
    std::string_view key() const override { return "two"; }
    bool is_active() override { return true; }
    Key initial_focus_stop() const override { return Key("page"); }
    void build(GraphBuilder& b) override {
      b.begin_stop("tabs");
      b.add_item(id("t1"), vt("t1"));
      b.begin_stop("page");
      b.add_item(id("p1"), vt("p1"));
    }
  };
  std::vector<std::string> spoken; int frame = 0;
  TwoStops screen;
  GraphNavigator nav{NavigatorHost{[&](std::string_view t, bool) { spoken.emplace_back(t); }, {}, [] { return true; }, [&] { return frame; }, {}, {}}};
  nav.attach(&screen); nav.ensure_focus();
  REQUIRE(!spoken.empty());
  CHECK(spoken.back().find("p1") != std::string::npos);
}

namespace {
// A screen whose first stop comes after the rest of it, as the main menu's buttons fade in after its links.
struct LateMenu : Screen {
  bool menu = false, other = true;
  std::string_view key() const override { return "late"; }
  bool is_active() override { return true; }
  Key initial_focus_stop() const override { return Key("menu"); }
  void build(GraphBuilder& b) override {
    if (menu) { b.begin_stop("menu"); b.add_item(id("continue"), vt("Continue")); b.add_item(id("load"), vt("Load")); }
    if (other) { b.begin_stop("version"); b.add_item(id("version"), vt("Version")); }
  }
};
}  // namespace

TEST_CASE("a first stop that comes late is landed on when it comes, unless the player has acted") {
  std::vector<std::string> spoken; int frame = 0;
  LateMenu screen;
  GraphNavigator nav{NavigatorHost{[&](std::string_view t, bool) { spoken.emplace_back(t); }, {}, [] { return true; }, [&] { return frame; }, {}, {}}};
  auto tick = [&] { frame += 100; nav.ensure_focus(); };   // past the idle-render throttle
  nav.attach(&screen); tick();
  REQUIRE(!spoken.empty());
  CHECK(spoken.back() == "Version");         // all there was
  screen.menu = true; tick();
  CHECK(spoken.back().find("Continue") != std::string::npos);   // the wanted stop came: focus went to it, said
  CHECK(nav.focused_id() == id("continue"));
  spoken.clear(); tick();
  CHECK(spoken.empty());                     // and only once
}

TEST_CASE("a late first stop does not take focus from a player who has moved") {
  std::vector<std::string> spoken; int frame = 0;
  LateMenu screen;
  screen.other = true;
  GraphNavigator nav{NavigatorHost{[&](std::string_view t, bool) { spoken.emplace_back(t); }, {}, [] { return true; }, [&] { return frame; }, {}, {}}};
  auto tick = [&] { frame += 100; nav.ensure_focus(); };
  nav.attach(&screen); tick();
  nav.on_action(ui_actions::Down);           // the player acts (nothing below: focus stays, but it is theirs)
  screen.menu = true; tick();
  CHECK(nav.focused_id() == id("version"));
}

TEST_CASE("coming back to a screen, the place the player left is landed on when it comes") {
  std::vector<std::string> spoken; int frame = 0;
  LateMenu menu_screen;
  menu_screen.menu = true;
  ListScreen other;
  GraphNavigator nav{NavigatorHost{[&](std::string_view t, bool) { spoken.emplace_back(t); }, {}, [] { return true; }, [&] { return frame; }, {}, {}}};
  auto tick = [&] { frame += 100; nav.ensure_focus(); };
  nav.attach(&menu_screen); tick();
  nav.on_action(ui_actions::Down);           // to Load
  REQUIRE(nav.focused_id() == id("load"));
  nav.attach(&other); tick();                // another screen in front
  menu_screen.menu = false;                  // back, and the menu has not faded in yet
  nav.attach(&menu_screen); tick();
  CHECK(nav.focused_id() == id("version"));
  menu_screen.menu = true; tick();
  CHECK(nav.focused_id() == id("load"));     // where the player was, not the first stop's landing
  CHECK(spoken.back().find("Load") != std::string::npos);
}

TEST_CASE("type-ahead: only letters start a search, a miss is spoken from the locale, markup is matched through") {
  struct Titles : Screen {
    std::string_view key() const override { return "titles"; }
    bool is_active() override { return true; }
    void build(GraphBuilder& b) override {
      b.begin_stop("items");
      b.add_item(id("1"), vt("#Load Game#"));
      b.add_item(id("2"), vt("DLC"));
      b.add_item(id("3"), vt("\xD0\x81\xD0\xBB\xD0\xBA\xD0\xB0"));   // Cyrillic "Yolka" with a capital Io
    }
  };
  std::vector<std::string> spoken; int frame = 0;
  Titles screen;
  NavigatorHost host{[&](std::string_view t, bool) { spoken.emplace_back(t); }, {}, [] { return true; }, [&] { return frame; }, {}, {}};
  host.plain_text = [](std::string_view t) { std::string out; for (char c : t) if (c != '#') out += c; return out; };
  GraphNavigator nav{host};
  nav.attach(&screen); nav.ensure_focus();
  auto tick = [&](std::u16string_view typed) {
    TypeaheadInput in; in.typed = typed; in.dt = 0.016; ++frame;
    spoken.clear(); nav.tick_typeahead(in);
    return spoken.empty() ? std::string() : spoken.back();
  };
  tick(u"");
  CHECK(tick(u"7") == "");                    // a digit is not a search
  CHECK(tick(u"l") == "#Load Game#");         // starts-with through the markup, ahead of the l in DLC
  nav.on_action(ui_actions::Activate);        // any action that is not the search's own ends the search
  CHECK(tick(u"\u0435") == "\xD0\x81\xD0\xBB\xD0\xBA\xD0\xB0");   // small ie finds capital Io
  nav.on_action(ui_actions::Activate);
  CHECK(tick(u"q") == "q, no match");
  nav.on_action(ui_actions::Activate);
  TypeaheadInput shifted; shifted.typed = u"D"; shifted.shift = true; shifted.dt = 0.016; ++frame;
  spoken.clear(); nav.tick_typeahead(shifted);
  CHECK(spoken.empty());                      // Shift+letter is a shortcut's, not a search
}

// Regression (2026-08-26): the search scope used to hold GraphNode* from the render you typed in; every arrow
// through the results rerenders (focus_at_column), so by the second arrow those pointers were freed arena memory
// and the focus landed on whatever the stale id resolved to (the tab row included). The scope is by ControlId now.
namespace {
struct WordsScreen : Screen {
  int builds = 0;
  std::string_view key() const override { return "words"; }
  bool is_active() override { return true; }
  std::string screen_name() const override { return "words"; }
  void build(GraphBuilder& b) override {
    ++builds;
    b.begin_stop("items");
    b.add_item(id("apple"), vt("apple"));
    b.add_item(id("banana"), vt("banana"));
    b.add_item(id("avocado"), vt("avocado"));
    b.add_item(id("apricot"), vt("apricot"));
  }
};
}  // namespace

TEST_CASE("type-ahead results survive rerenders between the typing and the arrows") {
  std::vector<std::string> spoken;
  int frame = 0;
  WordsScreen screen;
  GraphNavigator nav{NavigatorHost{[&](std::string_view t, bool) { spoken.emplace_back(t); }, {}, [] { return true; }, [&] { return frame; }, {}, {}}};
  nav.attach(&screen); nav.ensure_focus();
  auto tick = [&](std::u16string_view typed, bool down) {
    TypeaheadInput in; in.typed = typed; in.down_held = down; in.dt = 0.016; ++frame;
    spoken.clear(); nav.tick_typeahead(in);
    return spoken.empty() ? std::string() : spoken.back();
  };
  tick(u"", false);                        // the first tick only registers the screen for type-ahead
  CHECK(tick(u"a", false) == "apple");
  // Many rerenders before the first arrow: the render the scope was built from is long retired.
  for (int i = 0; i < 5; ++i) nav.announce_current();
  CHECK(tick(u"", true) == "avocado");
  CHECK(tick(u"", false) == "");           // arrow released: no step
  for (int i = 0; i < 5; ++i) nav.announce_current();
  CHECK(tick(u"", true) == "apricot");
  CHECK(tick(u"", false) == "");
  CHECK(tick(u"", true) == "banana");      // the substring tier (the a in banana) ranks last
  CHECK(tick(u"", false) == "");
  CHECK(tick(u"", true) == "apple");       // and the results wrap
  CHECK(screen.builds > 10);
}

namespace {
// A tab strip stop, then a page stop holding a plain line and two top-level tree groups (the skills window's
// Constellations tab). Home/End on a group must stay inside the page stop: the groups and the tab nodes share a
// null parent, and the sibling walk once ran into the tab strip (2026-08-27).
struct TabbedTreeScreen : Screen {
  std::string_view key() const override { return "tabbed"; }
  bool is_active() override { return true; }
  std::string screen_name() const override { return "tabbed"; }
  void build(GraphBuilder& b) override {
    b.begin_stop("tabs");
    b.start_row("tabs");
    b.add_item(id("t1"), vt("t1"));
    b.add_item(id("t2"), vt("t2"));
    b.end_row();
    b.begin_stop("page");
    b.add_item(id("hdr"), vt("hdr"));
    b.begin_group(id("g1"), vt("g1"));
    b.add_item(id("g1.s1"), vt("g1s1"));
    b.end_group();
    b.begin_group(id("g2"), vt("g2"));
    b.add_item(id("g2.s1"), vt("g2s1"));
    b.end_group();
  }
};
}  // namespace

TEST_CASE("Home/End on a top-level tree group stay within the page stop, never the tab strip") {
  std::vector<std::string> spoken;
  int frame = 0;
  TabbedTreeScreen screen;
  GraphNavigator nav{NavigatorHost{[&](std::string_view t, bool) { spoken.emplace_back(t); }, {}, [] { return true; }, [&] { return frame; }, {}, {}}};
  nav.attach(&screen); nav.ensure_focus();
  auto act = [&](std::string_view k) { spoken.clear(); nav.on_action(k); return spoken.empty() ? std::string() : spoken.back(); };
  CHECK(act(ui_actions::Next).find("hdr") != std::string::npos);   // into the page stop
  CHECK(act(ui_actions::Down).find("g1") != std::string::npos);
  CHECK(act(ui_actions::Down).find("g2") != std::string::npos);
  std::string home = act(ui_actions::Home);
  CHECK(home.find("hdr") != std::string::npos);
  CHECK(home.find("t1") == std::string::npos);
  CHECK(act(ui_actions::End).find("g2") != std::string::npos);
}

namespace {
// A titled list whose rows remove themselves on Enter (the stash screen's "your items").
struct VanishScreen : Screen {
  std::vector<std::string> items{"a", "b", "c"};
  std::string_view key() const override { return "vanish"; }
  bool is_active() override { return true; }
  std::string screen_name() const override { return "vanish"; }
  void build(GraphBuilder& b) override {
    b.begin_stop("tabs");
    auto tab = vt("stash"); tab->on_activate = [] {};
    b.add_item(id("tab0"), tab);
    b.begin_stop("mine");
    b.push_context("your items", "list");
    for (const std::string& i : items) {
      auto v = vt(i);
      v->on_activate = [this, i] { items.erase(std::find(items.begin(), items.end(), i)); };
      b.add_item(ControlId::structural(i), v);
    }
    b.pop_context();
  }
};
}  // namespace

TEST_CASE("Enter that removes the focused row lands on the next row and reads it as a sibling, not the title again") {
  std::vector<std::string> spoken;
  int frame = 0;
  VanishScreen screen;
  GraphNavigator nav{NavigatorHost{[&](std::string_view t, bool) { spoken.emplace_back(t); }, {}, [] { return true; }, [&] { return frame; }, {}, {}}};
  nav.attach(&screen); nav.ensure_focus();
  nav.focus_node(id("a"), false); frame += 100; nav.ensure_focus();
  spoken.clear();
  nav.on_action("ui.activate");   // removes "a"
  frame += 100; nav.ensure_focus();      // past the idle-render throttle: the rebuild, focus must land on "b"
  REQUIRE(!spoken.empty());
  CHECK(spoken.back() == "b");           // not "your items, b"
  spoken.clear();
  nav.on_action("ui.activate");   // removes "b"
  frame += 100; nav.ensure_focus();
  REQUIRE(!spoken.empty());
  CHECK(spoken.back() == "c");
}

TEST_CASE("a screen whose build throws shows nothing and is reported once; the navigator lives") {
  struct Broken : Screen {
    bool broken = true;
    std::string_view key() const override { return "broken"; }
    bool is_active() override { return true; }
    void build(GraphBuilder& b) override {
      b.begin_stop("items");
      b.add_item(id("a"), vt("a"));
      if (broken) b.add_item(id("a"), vt("again"));   // a duplicate id: the builder throws
    }
  };
  std::vector<std::string> spoken, logged; int frame = 0;
  Broken screen;
  NavigatorHost host{[&](std::string_view t, bool) { spoken.emplace_back(t); }, {}, [] { return true; }, [&] { return frame; }, {}, {}};
  host.log = [&](std::string_view m) { logged.emplace_back(m); };
  GraphNavigator nav{host};
  nav.attach(&screen);
  for (int i = 0; i < 5; i++) { frame += 100; nav.ensure_focus(); }
  CHECK_FALSE(nav.on_action(ui_actions::Down));
  CHECK(spoken.empty());
  REQUIRE(logged.size() == 1);
  CHECK(logged[0].find("Duplicate control id") != std::string::npos);
  screen.broken = false;                      // the screen recovers: it is read as if it had just appeared
  frame += 100; nav.ensure_focus();
  REQUIRE(!spoken.empty());
  CHECK(spoken.back().find("a") != std::string::npos);
}

TEST_CASE("Escape during a type-ahead search clears it and says so, instead of acting as Back") {
  struct Closable : Screen {
    int backs = 0;
    std::string_view key() const override { return "closable"; }
    bool is_active() override { return true; }
    std::vector<ScreenAction> actions() override { return {{std::string(action_ids::Back), [this] { ++backs; }}}; }
    void build(GraphBuilder& b) override {
      b.begin_stop("items");
      b.add_item(id("1"), vt("Continue"));
      b.add_item(id("2"), vt("Load"));
    }
  };
  std::vector<std::string> spoken; int frame = 0;
  Closable screen;
  GraphNavigator nav{NavigatorHost{[&](std::string_view t, bool) { spoken.emplace_back(t); }, {}, [] { return true; }, [&] { return frame; }, {}, {}}};
  nav.attach(&screen); nav.ensure_focus();
  auto tick = [&](std::u16string_view typed, bool escape) {
    TypeaheadInput in; in.typed = typed; in.escape_pressed = escape; in.dt = 0.016; ++frame;
    nav.tick_typeahead(in);
  };
  tick(u"", false);
  tick(u"l", false);
  CHECK(spoken.back() == "Load");
  // The host dispatches the key's action first, then feeds the type-ahead: the same frame, as in the game.
  spoken.clear();
  CHECK(nav.on_action(ui_actions::Back));
  tick(u"", true);
  CHECK(screen.backs == 0);
  REQUIRE(spoken.size() == 1);
  CHECK(spoken.back() == "Search cleared");
  nav.on_action(ui_actions::Back);            // with no search, Escape is Back again
  CHECK(screen.backs == 1);
}

TEST_CASE("the dump with contexts says what each row is under and its region") {
  struct GroupedScreen : Screen {
    std::string_view key() const override { return "grouped"; }
    bool is_active() override { return true; }
    void build(GraphBuilder& b) override {
      b.begin_stop("items");
      b.set_region(Key("group"));
      b.push_context("Group", "list");
      b.add_item(id("a"), vt("a"));
      b.add_item(id("b"), vt("b"));
      b.pop_context();
      b.add_item(id("free"), vt("free"));
    }
  } screen;
  GraphNavigator nav{NavigatorHost{[](std::string_view, bool) {}, {}, [] { return true; }, [] { return 0; }, {}, {}}};
  nav.attach(&screen);
  nav.ensure_focus();
  const std::string plain = nav.dump();
  CHECK(plain.find("under:") == std::string::npos);
  const std::string full = nav.dump(true);
  const std::size_t nothing = full.find("   under: (nothing)"), group = full.find("   under: Group"), region = full.find("   region: group");
  REQUIRE(nothing != std::string::npos);
  REQUIRE(group != std::string::npos);
  REQUIRE(region != std::string::npos);
  CHECK(group < full.find("a\n"));
  CHECK(nothing > full.find("b\n"));      // said when the rows leave the group
  CHECK(nothing < full.find("free"));
  // said once for the two rows that share it
  CHECK(full.find("   under: Group", group + 1) == std::string::npos);
}

namespace {
// A family tree opened on someone three generations down (the dynasty tree: the player's row).
struct DeepTreeScreen : Screen {
  bool row_only = true;
  std::string_view key() const override { return "deep"; }
  bool is_active() override { return true; }
  void build(GraphBuilder& b) override {
    b.begin_stop("tree");
    b.add_item(id("up"), vt("up"));
    b.begin_group(id("g1"), vt("grandfather"), true);
    b.begin_group(id("g2"), vt("father"), true);
    b.add_item(id("me"), vt("me"));
    b.add_item(id("brother"), vt("brother"));
    b.end_group();
    b.end_group();
    b.set_start(id("me"));
    if (row_only) b.entry_says_row_only();
  }
};
}  // namespace

TEST_CASE("a screen whose landings say only their row: opening deep in a tree, or coming back, reads that row") {
  std::vector<std::string> spoken;
  int frame = 0;
  DeepTreeScreen screen;
  GraphNavigator nav{NavigatorHost{[&](std::string_view t, bool) { spoken.emplace_back(t); }, {}, [] { return true; }, [&] { return frame; }, {}, {}}};
  nav.attach(&screen);
  nav.ensure_focus();
  REQUIRE(!spoken.empty());
  CHECK(spoken.back().find("me") != std::string::npos);
  CHECK(spoken.back().find("father") == std::string::npos);
  CHECK(spoken.back().find("grandfather") == std::string::npos);
  spoken.clear();
  nav.on_action(ui_actions::Down);   // a move after it is as any other
  REQUIRE(!spoken.empty());
  CHECK(spoken.back().find("brother") != std::string::npos);
  CHECK(spoken.back().find("father") == std::string::npos);
  // away to another screen and back: the place left is landed on, saying only its row
  ListScreen other;
  nav.attach(&other);
  frame += 100; nav.ensure_focus();
  spoken.clear();
  nav.attach(&screen);
  frame += 100; nav.ensure_focus();
  REQUIRE(!spoken.empty());
  CHECK(spoken.back().find("brother") != std::string::npos);
  CHECK(spoken.back().find("father") == std::string::npos);

  // without it, the landing says the path down (the rule everywhere else)
  std::vector<std::string> said;
  DeepTreeScreen plain;
  plain.row_only = false;
  GraphNavigator nav2{NavigatorHost{[&](std::string_view t, bool) { said.emplace_back(t); }, {}, [] { return true; }, [] { return 0; }, {}, {}}};
  nav2.attach(&plain);
  nav2.ensure_focus();
  REQUIRE(!said.empty());
  CHECK(said.back().find("grandfather") != std::string::npos);
}
