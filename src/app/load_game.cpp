// The Load Game screen (`mainmenu_load` in the base layer; game/gui/frontend_load.gui, whose `widget_load_game` the
// in-game load window, `ingame_load_ingame` in the `confirmation` layer, uses too: one model for both), and the
// in-game Save Game window (`save_game_window`, game/gui/window_save_game.gui), whose list of saves is the same rows.
//
// After wotr-access's SaveLoadScreen: the saves are one list, each a row that Enter selects; what the game then
// shows about the selected save is read at once after the row and is a stop of its own to read line by line; then
// Delete Game and Load, which act on the selected save, then the screen's own controls, each a stop. The list and
// the selected save are named ("Save games", "Selected save"), read when Tab comes to them.
// Widgets are found by the names the .gui file gives them, never by position.
#include <memory>

#include "app/screens.h"
#include "app/modelled_screen.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;


std::string join_sentences(const std::vector<std::string>& parts) {
  const loc::Punctuation& p = loc::current().punctuation();
  std::string out;
  for (const std::string& part : parts) {
    if (part.empty()) continue;
    if (!out.empty()) out += game::ends_sentence(out) ? p.words : p.sentence;
    out += part;
  }
  return out;
}

// What the game shows about the selected save (the .gui file's `load_info`), as one spoken run. The file name and
// the character are left out, and so is anything in `said`: the row says them.
std::string preview_summary(Widget surface, const std::string& said) {
  const Widget info = game::is_widget(surface) ? game::find(surface, "load_info") : nullptr;   // lint: any (when spoken; model() finds it)
  if (!info) return {};
  std::vector<std::string> parts;
  for (const game::Item& item : game::items(info)) {
    if (item.kind != game::Kind::Text) continue;
    const std::string n = game::name(item.widget);
    if (n == "filename" || n == "character") continue;
    if (!item.label.empty() && said.find(item.label) != std::string::npos) continue;
    parts.push_back(item.label);
  }
  return join_sentences(parts);
}

// The small pictures beside a save's name: an Ironman save, an invalid one, one that needs mods or another version,
// one that cannot earn achievements. Each says what it means in its tooltip; the cloud has none, and the game's own
// word for it is used.
std::string save_flags(Parts& parts, ItemNodes& nodes, const game::Item& row, int frame) {
  const Widget name = parts.find(row.widget, "name");
  const Widget holder = name ? game::parent(name) : nullptr;
  if (!holder) return {};
  std::vector<std::string> flags;
  int index = 0;
  for (Widget k : game::shown_children(holder)) {
    index++;
    if (game::is_text(k) || game::name(k) == "expander") continue;
    // The Ironman picture sits inside a holder that carries no tooltip itself.
    const std::vector<Widget> inner = game::shown_children(k);
    const Widget tip_source = inner.size() == 1 ? inner[0] : k;
    std::string said;
    for (const std::string& line : nodes.tip_lines(row.key + ":flag" + std::to_string(index), tip_source, frame))
      said += (said.empty() ? "" : loc::current().punctuation().list) + line;
    if (said.empty() && game::name(k) == "cloud_save_icon") said = game::speakable(game::localize("LOAD_CLOUDSAVE_TOOLTIP"));
    if (!said.empty()) flags.push_back(std::move(said));
  }
  std::string out;
  for (const std::string& f : flags) out += (out.empty() ? "" : loc::current().punctuation().list) + f;
  return out;
}

// What a window's header holds (its title, which is the screen's name, and its close or back button, which Escape
// is), and the button behind a window that fills the screen (a click outside it): not rows.
bool is_frame(const game::Item& item) {
  if (item.key.find("/header/") != std::string::npos) return true;
  return item.kind == game::Kind::Button && item.label.empty() && item.key.rfind('/') == 0;
}

class LoadGameScreen : public ModelledScreen {
 public:
  LoadGameScreen(std::string key, std::string layer, std::string surface, int fixed_layer, std::string view)
      : ModelledScreen(std::move(key), std::move(layer), std::move(surface), fixed_layer) {
    known_by({std::move(view)});
  }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    surface_ = surface;
    const Widget root = surface.widget;
    const Widget list = game::first_where(root, [](Widget w) { return game::is_scroll_area(w); });
    const Widget info = part(root, "load_info");
    const int frame = current_frame();

    // ---- the saves ----
    if (list) {
      b.begin_stop("saves").push_context(loc::text("section.saves"));
      const std::string base = game::path(root, list);
      for (game::Item& item : game::items(list)) {
        if (item.kind != game::Kind::Button) continue;
        item.key = base + item.key;
        // What the small pictures beside the name say (a cloud save, one that needs mods...) is read after the
        // row, where a tooltip is: nearly every save has some, and the name must come first and fast.
        RowExtras extras;
        extras.description = save_flags(parts(), nodes_, item, frame);
        auto vt = nodes_.node(surface_, item, item.label, extras);
        // Once this save is the selected one, what the game shows about it is part of its row: read after
        // "selected" when Enter picks it, and whenever focus comes back to it.
        const Widget row = item.widget;
        const game::Surface where{nullptr, surface_.layer, surface_.name, 0, false};
        const std::string flags = extras.description;
        vt->announcements.push_back(core::NodeAnnouncement(
            [row, where, flags] {
              if (!game::is_widget(row) || !game::is_button(row) || !game::pressed_in(row).value_or(false)) return std::string();
              return preview_summary(game::find_surface(where.layer, where.name).widget, flags);
            },
            true, core::announcement_kinds::kTooltip));
        b.add_item(ItemNodes::id(item, "load:"), vt);
      }
      b.pop_context();
    }

    // ---- the selected save, line by line; then what can be done with it ----
    if (info) {
      // Its first line is the file's name: named, so Tab from the list says where it came to.
      b.begin_stop("details").push_context(loc::text("section.selected_save"));
      const std::string base = game::path(root, info);
      for (game::Item& item : game::items(info)) {
        if (item.kind != game::Kind::Text) continue;   // the coat of arms and the portrait are pictures
        item.key = base + item.key;
        b.add_item(ItemNodes::id(item, "load:"), nodes_.node(surface_, item, item.label));
      }
      b.pop_context();
    }
    for (const char* name : {"delete_button", "load_button"})
      if (const Widget button = part(root, name)) {
        game::Item item = game::describe(button, game::path(root, button));
        b.begin_stop(core::Key(name));
        b.add_item(ItemNodes::id(item, "load:"), nodes_.node(surface_, item, nodes_.label(item, frame)));
      }

    // ---- the screen's own controls: Show Invalid Savegames, Back, Delete All ----
    for (game::Item& item : game::items(root)) {
      if (!item.button || is_frame(item)) continue;
      const std::string n = game::name(item.widget);
      if (n == "delete_button" || n == "load_button") continue;
      if ((list && game::is_under(item.widget, list)) || (info && game::is_under(item.widget, info))) continue;
      b.begin_stop(core::Key("control:" + item.key));
      b.add_item(ItemNodes::id(item, "load:"), nodes_.node(surface_, item, nodes_.label(item, frame)));
    }
  }

 private:
  ItemNodes nodes_{*this};
  game::Surface surface_;
};

// The Save Game window. From the picture: the title "Save Game" with a close button; "Save Name:" over a field
// holding the game's suggested name (the game gives the field the keyboard as the window opens); "Save to Cloud", a
// check box with a cloud; the existing saves (only those of this version, unless "Show invalid" is ticked), each a
// button that puts its name in the field, to save over it; "Show invalid"; Cancel and Save.
// Stops: the name (with the game's line saying a name will not do, when it shows), Save to Cloud, the saves, then
// each control below them. Focus starts on the name: Enter there starts typing, and Enter again saves (the field's
// own Return is Save).
class SaveGameScreen : public ModelledScreen {
 public:
  // in a game the save window; in the front end the same window, made by another view, for an Ironman game's first save
  SaveGameScreen() : ModelledScreen("save_game", "confirmation", "save_game_window") {
    known_by({"CSaveGameWindow", "CFrontendIronmanSaveGameWindow"});
  }
  core::Key initial_focus_stop() const override { return core::Key("name"); }

  void model(core::GraphBuilder& b, const game::Surface& surface) override {
    surface_ = surface;
    const Widget root = surface.widget;
    const Widget field = need(root, "save_name");
    if (!field) return;
    const Widget list = game::first_where(root, [](Widget w) { return game::is_scroll_area(w); });
    const Widget cloud = part(root, "cloud_save_area");
    const int frame = current_frame();
    std::vector<game::Item> items;
    for (game::Item& item : game::items(root))
      if (!is_frame(item)) items.push_back(std::move(item));
    std::string stop;
    for (std::size_t i = 0; i < items.size(); i++) {
      const game::Item& item = items[i];
      if (captions::is_caption(items, i)) continue;
      const bool in_list = list && game::is_under(item.widget, list);
      // The stop a row belongs to: the name and what is said about it, the cloud, the saves, or a control of its own.
      std::string want;
      if (in_list) want = "saves";
      else if (cloud && game::is_under(item.widget, cloud)) want = "cloud";
      else if (item.widget == field || (stop == "name" && !item.button)) want = "name";
      else want = item.button ? "control:" + item.key : stop;
      if (want != stop) {
        if (stop == "saves") b.pop_context();
        b.begin_stop(core::Key(want));
        if (want == "saves") b.push_context(loc::text("section.saves"));
        stop = want;
      }
      RowExtras extras;
      if (in_list) extras.description = save_flags(parts(), nodes_, item, frame);
      const std::string label = in_list ? item.label : nodes_.label(items, i, frame);
      if (label.empty() && !item.button) continue;
      b.add_item(ItemNodes::id(item, "save:"), nodes_.node(surface_, item, label, extras));
    }
    if (stop == "saves") b.pop_context();
  }

 private:
  ItemNodes nodes_{*this};
  game::Surface surface_;
};

}  // namespace

void register_load_game(core::ScreenManager& screens) {
  screens.register_screen(std::make_unique<LoadGameScreen>("load_game", "_layer_", "mainmenu_load", 1, "CFrontEndLoadView"));
  screens.register_screen(std::make_unique<LoadGameScreen>("load_game_ingame", "confirmation", "ingame_load_ingame", 0,
                                                                   "CLoadIngameWindow"));
  screens.register_screen(std::make_unique<SaveGameScreen>());
}

}  // namespace ck3::app
