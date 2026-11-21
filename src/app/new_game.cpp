// New Game: the start date and character screen (`frontend_bookmarks` in the base layer;
// game/gui/frontend_bookmarks.gui). Modelled from the picture of it: year tabs across the top, the chosen year's
// bookmarks down the left, the bookmark's characters standing on a map, a panel on the right that tells the
// bookmark's story until a character is picked and then tells theirs, with Start; "Play as any Ruler" at the
// bottom left; a bar along the bottom with Back, Game Rules, Difficulty, Ironman, Achievements and the DLC.
//
// The stops follow the order a start is made in: the year, the bookmark, the character, the character's details
// and Start, then playing as anyone, the options, the DLC, and last Start Tutorial and Back. Focus lands on the
// chosen bookmark. Tab names the stop it lands in ("Start date", "Bookmarks", "Characters", "Selected character",
// "Game options", "DLC"; the user, 2026-11-19): the picture shows these as places, and the rows alone ("1066",
// "Sūn Zhōng, 25") do not say which one Tab came to. The lone "Play as any Ruler" and the ways out say it themselves. Picking a bookmark or a character says "selected" and then what the panel on the right now
// says, so nobody has to go and look for it.
//
// Widgets are found by the names the .gui file gives them, never by position. Starting a game is the player's
// act: Start, Start Tutorial and "Play as any Ruler" are plain buttons here.
#include <memory>

#include "app/screens.h"
#include "app/modelled_screen.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "core/overlay_screens.h"
#include "game/keys.h"
#include "game/rules.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

constexpr const char* kLayer = "_layer_";
constexpr const char* kSurface = "frontend_bookmarks";
constexpr const char* kPick = "bookmark_character_selection_button";   // a character not yet picked

std::string joined(const std::vector<std::string>& parts, const std::string& separator) {
  std::string out;
  for (const std::string& p : parts)
    if (!p.empty()) out += (out.empty() ? "" : separator) + p;
  return out;
}

std::string sentences(const std::vector<std::string>& parts) {
  const loc::Punctuation& p = loc::current().punctuation();
  std::string out;
  for (const std::string& part : parts) {
    if (part.empty()) continue;
    if (!out.empty()) out += game::ends_sentence(out) ? p.words : p.sentence;
    out += part;
  }
  return out;
}

// "Difficulty:" is a caption for what stands beside it; as a control's name it is "Difficulty".
std::string without_colon(std::string s) {
  for (const char* colon : {":", "\xEF\xBC\x9A"}) {
    const std::string_view c(colon);
    if (s.size() >= c.size() && s.compare(s.size() - c.size(), c.size(), c) == 0) s.erase(s.size() - c.size());
  }
  return s;
}

// A character's banner. The picture shows the name large with the dynasty under it, and beneath the banner, small,
// the title and how hard the start is; the widgets come the other way round (the lower pair first). Read as the
// picture reads: the texts in their groups, the groups last to first.
std::string character_label(Widget button) {
  std::vector<std::pair<Widget, std::vector<std::string>>> groups;
  const auto collect = [&](const auto& self, Widget w, int depth) -> void {
    if (depth > 40 || game::hidden(w)) return;
    if (game::is_text(w)) {
      const std::string t = game::speakable(game::raw_text(w));
      if (t.empty()) return;
      const Widget p = game::parent(w);
      if (groups.empty() || groups.back().first != p) groups.push_back({p, {}});
      groups.back().second.push_back(t);
      return;
    }
    for (Widget k : game::children(w)) self(self, k, depth + 1);
  };
  collect(collect, button, 0);
  std::vector<std::string> parts;
  for (auto g = groups.rbegin(); g != groups.rend(); ++g)
    for (const std::string& t : g->second) parts.push_back(t);
  return joined(parts, loc::current().punctuation().list);
}

// A character's holder on the map has one button showing: the one to pick them with, or, once picked, another.
Widget character_button(Widget holder) {
  return game::first_where(holder, [](Widget w) { return game::is_button(w); });
}
bool character_picked(Widget holder) {
  if (!game::is_widget(holder)) return false;
  const Widget button = character_button(holder);
  return button && game::name(button) != kPick;
}

// The picked character's panel, in the order to read it: the texts and Start. The picture shows the character's
// portrait first, with one or two relatives beside it and their names under them ("Sancha (Mother)"); those captions
// come first among the widgets, before the character's own name. Read them after the character's own facts, just
// before the story. The bookmark's name and date at the top are not the character's and are left out.
std::vector<game::Item> character_lines(Widget panel) {
  std::vector<game::Item> all, lines;
  if (!panel || !game::is_widget(panel)) return lines;
  const Widget bookmark = game::find(panel, "bookmark_info");   // lint: any (a part of a panel model() finds)
  for (game::Item& item : game::items(panel)) {
    if (bookmark && game::is_under(item.widget, bookmark)) continue;
    // the portraits and the coat of arms are pictures (the dynasty's name is a text too)
    if (item.kind != game::Kind::Text && game::name(item.widget) != "start_button") continue;
    all.push_back(std::move(item));
  }
  // The .gui file calls the relatives' captions `character_name` too: the character's own is the last of them.
  std::size_t own = all.size();
  for (std::size_t i = 0; i < all.size(); i++)
    if (game::name(all[i].widget) == "character_name") own = i;
  if (own == all.size()) return all;
  std::size_t story = all.size();
  for (std::size_t i = own; i < all.size() && story == all.size(); i++) {
    const std::string n = game::name(all[i].widget);
    if (n == "character_text" || n == "start_button") story = i;
  }
  for (std::size_t i = own; i < story; i++) lines.push_back(all[i]);
  for (std::size_t i = 0; i < own; i++) lines.push_back(all[i]);
  for (std::size_t i = story; i < all.size(); i++) lines.push_back(all[i]);
  return lines;
}

std::string character_summary(Widget panel) {
  std::vector<std::string> parts;
  for (const game::Item& item : character_lines(panel))
    if (item.kind == game::Kind::Text) parts.push_back(item.label);
  return sentences(parts);
}

// The star beside a bookmark's name: the .gui file puts a picture after the name while the bookmark is the
// recommended one, with no word and no tooltip. The game's own words for it are under a key.
std::string recommended_mark(Widget button) {
  const Widget name = game::first_where(button, [](Widget w) { return game::is_text(w); });
  const Widget row = name ? game::parent(name) : nullptr;
  if (!row) return {};
  for (Widget k : game::shown_children(row))
    if (game::class_name(k) == "CPdxGuiIcon") return game::speakable(game::localize("RECOMMEND_START_BOOKMARK"));
  return {};
}

class NewGameScreen : public ModelledScreen {
 public:
  NewGameScreen() : ModelledScreen("new_game", kLayer, kSurface, 1) {}
  // The screen's own heading: "Select Start Date and Character".
  std::string screen_name() const override {
    const game::Surface s = surface_now();
    const Widget tutorial = game::is_widget(s.widget) ? game::find(s.widget, "play_tutorial") : nullptr;   // lint: any (a name only)
    const Widget bar = tutorial ? game::parent(tutorial) : nullptr;
    if (!bar) return {};
    for (Widget k : game::shown_children(bar))
      if (game::is_text(k)) return game::speakable(game::raw_text(k));
    return {};
  }
  core::Key initial_focus_stop() const override { return core::Key("bookmarks"); }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    surface_ = surface;
    const Widget root = surface.widget;
    frame_ = current_frame();
    add_buttons(b, "dates", "section.start_date", need(root, "bookmark_groups"), false);
    add_buttons(b, "bookmarks", "section.bookmarks", need(root, "bookmarks"), true);
    add_characters(b, part(root, "map_characters"));
    add_character_details(b, part(root, "selected_character_info"));
    part(root, "not_selected_character_info");   // read when a date's row is spoken: gone means missing
    parts().expect(root, "dlc_list_overlay");      // the DLC list's own screen comes up by it (dlc_list.cpp)
    if (const Widget any = part(root, "pick_any_character_button")) {
      b.begin_stop("any");
      add_item(b, game::describe(any, game::path(root, any)));
    }
    add_bottom(b, need(root, "bottom_panel"));
  }

 private:
  game::Surface names() const { return {nullptr, surface_.layer, surface_.name, 0, false}; }

  void add_item(core::GraphBuilder& b, const game::Item& item) {
    const std::string label = nodes_.label(item, frame_);
    if (label.empty()) return;
    b.add_item(ItemNodes::id(item, "newgame:"), nodes_.node(surface_, item, label));
  }

  // The year tabs, or the year's bookmarks: buttons of which one is the chosen one. The picture shows which by a
  // glow, a texture layer no widget stands for; what the widgets carry is that the chosen button lets the mouse
  // through (the .gui file binds `alwaystransparent` to the same test as the glow). A bookmark, once chosen, also
  // reads what the panel on the right says about it (while no character is picked).
  void add_buttons(core::GraphBuilder& b, const char* stop, const char* section, Widget holder, bool with_story) {
    if (!holder) return;
    const Widget root = surface_.widget;
    b.begin_stop(stop).push_context(loc::text(section));
    const std::string base = game::path(root, holder);
    for (game::Item& item : game::items(holder)) {
      if (item.kind != game::Kind::Button || item.label.empty()) continue;
      item.key = base + item.key;
      const Widget row = item.widget;
      auto chosen = [row] { return game::is_widget(row) && game::mouse_through(row); };
      RowExtras extras;
      if (with_story) extras.description = recommended_mark(row);
      auto vt = nodes_.node(surface_, item, item.label, extras);
      vt->announcements.push_back(controls::selected_part(chosen));
      if (with_story) {
        const std::string said = extras.description;
        const game::Surface where = names();
        const std::string label = item.label;
        vt->announcements.push_back(core::NodeAnnouncement(
            [chosen, where, label, said] {
              if (!chosen()) return std::string();
              const Widget now = game::find_surface(where.layer, where.name).widget;
              const Widget panel = game::is_widget(now) ? game::find(now, "not_selected_character_info") : nullptr;   // lint: any (when spoken; model() finds it)
              if (!panel) return std::string();
              // the panel opens with the bookmark's name, which the row has just said
              std::vector<std::string> parts;
              for (const game::Item& text : game::items(panel))
                if (text.kind == game::Kind::Text && text.label != label && text.label != said) parts.push_back(text.label);
              return sentences(parts);
            },
            true, core::announcement_kinds::kTooltip));
      }
      const core::ControlId id = ItemNodes::id(item, "newgame:");
      b.add_item(id, vt);
      if (chosen()) b.set_start(id);
    }
    b.pop_context();
  }

  void add_characters(core::GraphBuilder& b, Widget map) {
    if (!map) return;
    b.begin_stop("characters").push_context(loc::text("section.characters"));
    const game::Surface where = names();
    int index = 0;
    for (Widget holder : game::shown_children(map)) {
      const int i = index++;
      const Widget button = character_button(holder);
      if (!button) continue;
      const std::string label = character_label(button);
      if (label.empty()) continue;
      auto vt = controls::button(
          [label] { return label; },
          [holder] {
            if (!game::is_widget(holder)) return;
            const Widget pick = character_button(holder);
            if (pick && game::name(pick) == kPick && !game::disabled(pick)) game::click(pick);
          });
      vt->announcements.push_back(controls::selected_part([holder] { return character_picked(holder); }));
      // Once picked, the panel on the right is this character's: read it after "selected".
      vt->announcements.push_back(core::NodeAnnouncement(
          [holder, where] {
            if (!character_picked(holder)) return std::string();
            const Widget now = game::find_surface(where.layer, where.name).widget;
            const Widget panel = game::is_widget(now) ? game::find(now, "selected_character_info") : nullptr;   // lint: any (when spoken; model() finds it)
            return panel ? character_summary(panel) : std::string();
          },
          true, core::announcement_kinds::kTooltip));
      // One identity for a character whichever of their two buttons is showing.
      b.add_item(core::ControlId::referenced(holder, core::Key("newgame:character:" + std::to_string(i))), vt);
    }
    b.pop_context();
  }

  // The picked character line by line, then Start.
  void add_character_details(core::GraphBuilder& b, Widget panel) {
    if (!panel) return;
    const std::string base = game::path(surface_.widget, panel);
    bool any = false;
    for (game::Item& item : character_lines(panel)) {
      item.key = base + item.key;
      if (!any) b.begin_stop("character").push_context(loc::text("section.selected_character"));
      any = true;
      if (game::name(item.widget) != "start_button") { add_item(b, item); continue; }
      // Start's tooltip is not read. CFrontEndGameSetupView::PlayTooltip (read whole, 2026-11-18) answers
      // "Choose a Character in the Bookmark before starting the game" exactly while a character IS chosen and
      // nothing while none is: the game's own test is the wrong way round. A mouse player sees it only by
      // resting on the button; read after "Start" every time, it would send the player back to choose again.
      const Widget start = item.widget;
      const std::string label = item.label;
      b.add_item(ItemNodes::id(item, "newgame:"),
                 controls::button([label] { return label; },
                                  [start] { if (game::is_widget(start) && game::is_button(start) && !game::disabled(start)) game::click(start); },
                                  [start] { return !(game::is_widget(start) && game::disabled(start)); }));
    }
    if (any) b.pop_context();
  }

  // The bar along the bottom, in its order, as three stops: the options, the DLC, and the ways out.
  void add_bottom(core::GraphBuilder& b, Widget bottom) {
    const Widget root = surface_.widget;
    std::vector<game::Item> ways_out;
    if (const Widget tutorial = part(root, "play_tutorial"))
      ways_out.push_back(game::describe(tutorial, game::path(root, tutorial)));
    if (bottom) {
      const std::string base = game::path(root, bottom);
      const Widget back = part(bottom, "back_button");
      const Widget mini = part(bottom, "game_rules_mini");
      const Widget achievements = part(bottom, "achievements");
      const Widget ironman = part(bottom, "buttons");
      bool mini_done = false, achievements_done = false, ironman_done = false, in_dlc = false;
      // One context is open from here to the end: the options', then the DLC's.
      b.begin_stop("options").push_context(loc::text("section.game_options"));
      for (game::Item& item : game::items(bottom)) {
        item.key = base + item.key;
        if (back && game::is_under(item.widget, back)) { ways_out.push_back(item); continue; }
        if (mini && game::is_under(item.widget, mini)) {
          if (!mini_done) add_difficulty(b, mini);
          mini_done = true;
          continue;
        }
        if (ironman && game::is_under(item.widget, ironman)) {
          if (!ironman_done) add_ironman(b, ironman, item.label);
          ironman_done = true;
          continue;
        }
        if (achievements && game::is_under(item.widget, achievements)) {
          if (!achievements_done) add_status_line(b, achievements);
          achievements_done = true;
          continue;
        }
        if (item.kind == game::Kind::Text && !in_dlc) {   // "DLC:": the name of what follows
          b.pop_context();
          b.begin_stop("dlc").push_context(without_colon(item.label));
          in_dlc = true;
          continue;
        }
        add_item(b, item);
      }
      b.pop_context();
    }
    if (!ways_out.empty()) {
      b.begin_stop("leave");
      for (const game::Item& item : ways_out) add_item(b, item);
    }
  }

  // "Difficulty:" between two arrows is the game rule of that name (the .gui file's `hbox_game_rules_mini`): a
  // list to pick from, each setting with what it does. The game applies it at once here, arrow press by arrow press.
  void add_difficulty(core::GraphBuilder& b, Widget mini) {
    core::Screen* screen = this;
    std::vector<Widget> texts, arrows;
    const auto collect = [&](const auto& self, Widget w, int depth) -> void {
      if (depth > 12 || game::hidden(w)) return;
      if (game::is_button(w)) { arrows.push_back(w); return; }
      if (game::is_text(w)) texts.push_back(w);
      for (Widget k : game::children(w)) self(self, k, depth + 1);
    };
    collect(collect, mini, 0);
    if (texts.size() < 2) return;
    const std::string label = without_colon(game::speakable(game::raw_text(texts[0])));
    const Widget shown = texts[1];
    const Widget next = arrows.size() >= 2 ? arrows[1] : nullptr;   // left arrow, value, right arrow
    auto value = [shown] {
      return game::is_widget(shown) && game::is_text(shown) ? game::speakable(game::raw_text(shown)) : std::string();
    };
    auto open_list = [screen, label, value, next] {
      std::vector<std::string> names, descriptions;
      int chosen = -1;
      const std::string now = value();
      for (const game::rules::Option& o : game::rules::options("difficulty")) {
        names.push_back(game::speakable(o.name));
        if (names.back() == now) chosen = static_cast<int>(names.size()) - 1;
        std::string what = game::speakable(o.description);
        if (o.blocks_achievements) {
          const std::string warning = game::speakable(game::localize("GAME_RULE_BLOCKS_ACHIEVEMENTS"));
          if (!warning.empty()) what += (what.empty() ? "" : loc::current().punctuation().words) + warning;
        }
        descriptions.push_back(std::move(what));
      }
      if (names.empty() || chosen < 0) return;
      const int count = static_cast<int>(names.size());
      core::ChoiceScreen::open(
          *screen, label, std::move(names), chosen,
          [next, chosen, count](int index) {
            // the right arrow steps one setting on and wraps: press it as often as it takes
            if (!game::is_widget(next) || !game::is_button(next) || game::disabled(next)) return;
            for (int presses = ((index - chosen) % count + count) % count; presses > 0; presses--) game::click(next);
          },
          {}, std::move(descriptions));
    };
    auto vt = controls::dropdown([label] { return label; }, value, open_list, [next] { return next != nullptr; });
    b.add_item(core::ControlId::referenced(mini, core::Key("newgame:difficulty")), vt);
  }

  // Ironman Mode is two check boxes, one shown while it is off and one while it is on: one toggle here.
  void add_ironman(core::GraphBuilder& b, Widget holder, const std::string& label) {
    auto showing_one = [holder] {
      return game::is_widget(holder) ? game::first_where(holder, [](Widget w) { return game::is_button(w); }) : nullptr;
    };
    auto vt = controls::toggle([label] { return label; }, [showing_one] { return game::toggle_checked(showing_one()); },
                               [showing_one] {
                                 const Widget button = showing_one();
                                 if (button && !game::disabled(button)) game::click(button);
                               },
                               {}, {}, false);
    core::Screen* screen = this;
    vt->on_tooltip = [screen, showing_one] { ItemNodes::open_tooltip(*screen, showing_one()); };
    vt->announcements.push_back(
        controls::tooltip_part([showing_one, label] { return ItemNodes::tooltip_summary(showing_one(), label); }));
    b.add_item(core::ControlId::referenced(holder, core::Key("newgame:ironman")), vt);
  }

  // "Achievements" over "Available" as one line, with the panel's tooltip, which says why.
  void add_status_line(core::GraphBuilder& b, Widget panel) {
    core::Screen* screen = this;
    const std::string label = game::label_of(panel);
    if (label.empty()) return;
    auto vt = controls::text([panel, label] { return game::is_widget(panel) ? game::label_of(panel) : label; },
                             [screen, panel] { ItemNodes::open_tooltip(*screen, panel); });
    vt->announcements.push_back(
        controls::tooltip_part([panel, label] { return ItemNodes::tooltip_summary(panel, label); }));
    b.add_item(core::ControlId::referenced(panel, core::Key("newgame:achievements")), vt);
  }

  ItemNodes nodes_{*this};
  game::Surface surface_;   // as read by the build in progress: never used outside one
  int frame_ = 0;
};

// "Welcome to Crusader Kings III" (`tutorial_prompt_overlay`): shown over New Game the first time it is opened and
// by its Start Tutorial button. From the picture: a title, two lines of welcome, and two panels side by side, each a
// character's name, what their tutorial is, their portrait, and a Start Tutorial button.
// Focus lands on the welcome, so it is read. The two tutorials are one list: each row is the character's name and
// the button's caption, with the panel's text read after it. Escape is the window's close: the game then stops
// offering the prompt (CFrontEndGameSetupView::OnSkipTutorial), as it does for a mouse player who closes it.
class TutorialPromptScreen : public core::Screen {
 public:
  std::string_view key() const override { return "tutorial_prompt"; }
  bool is_active() override { return overlay() != nullptr; }
  int layer() const override { return 2; }
  bool wrap() const override { return true; }
  std::string screen_name() const override {
    const Widget w = overlay();
    const Widget title = w ? game::find(w, "header_text") : nullptr;   // lint: any (not a modelled screen)
    return title ? game::label_of(title) : std::string();
  }
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [] { game::keys::pass_to_game(game::keys::Escape); }}};
  }

  void build(core::GraphBuilder& b) override {
    const Widget w = overlay();
    if (!w) return;
    const game::Surface surface = showing(kLayer, kSurface);
    const Widget header = game::find(w, "header");   // lint: any (not a modelled screen)
    const std::string base = game::path(surface.widget, w);
    const loc::Punctuation& p = loc::current().punctuation();
    bool past_welcome = false, in_list = false;
    std::vector<std::string> panel;   // the texts read since the last row: the welcome, then a panel's name and story
    for (game::Item& item : game::items(w)) {
      if (header && game::is_under(item.widget, header)) continue;
      if (game::parent(item.widget) == w) continue;   // the button behind the window that fills the screen
      item.key = base + item.key;
      if (item.kind == game::Kind::Text) {
        panel.push_back(item.label);
        continue;
      }
      if (!past_welcome) {   // the first picture or button ends the welcome: its lines are one row, read at once
        past_welcome = true;
        const std::string welcome = sentences(panel);
        panel.clear();
        if (!welcome.empty()) {
          b.begin_stop("welcome");
          b.add_item(core::ControlId::structural(core::Key("tutorial:welcome")), controls::text([welcome] { return welcome; }));
        }
      }
      if (item.kind != game::Kind::Button || item.label.empty() || panel.empty()) continue;   // a portrait
      const Widget button = item.widget;
      const std::string label = panel[0] + p.list + item.label;
      std::vector<std::string> rest(panel.begin() + 1, panel.end());
      const std::string about = sentences(rest);
      panel.clear();
      if (!in_list) b.begin_stop("tutorials");
      in_list = true;
      auto vt = controls::button([label] { return label; }, [button] {
        if (game::is_widget(button) && game::is_button(button) && !game::disabled(button)) game::click(button);
      });
      vt->announcements.push_back(controls::tooltip_part([about] { return about; }));
      b.add_item(ItemNodes::id(item, "tutorial:"), vt);
    }
  }

 private:
  static Widget overlay() {
    const game::Surface s = showing(kLayer, kSurface);
    return game::is_widget(s.widget) ? game::find(s.widget, "tutorial_prompt_overlay") : nullptr;   // lint: any (not a modelled screen)
  }
  ItemNodes nodes_{*this};
};

}  // namespace

void register_new_game(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<NewGameScreen>());
  screens.register_screen(std::make_unique<TutorialPromptScreen>());
}

}  // namespace ck3::app
