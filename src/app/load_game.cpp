// The Load Game screen (`mainmenu_load` in the base layer; game/gui/frontend_load.gui, whose `widget_load_game` the
// in-game load window uses too).
//
// After wotr-access's SaveLoadScreen: the saves are one list, each a row that Enter selects; what the game then
// shows about the selected save is read at once after the row and is a stop of its own to read line by line; then
// Delete Game and Load, which act on the selected save, then the screen's own controls, each a stop.
// Widgets are found by the names the .gui file gives them, never by position.
#include <memory>

#include "app/screens.h"
#include "app/surface_screen.h"
#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "game/keys.h"

namespace ck3::app {
namespace {

using game::Widget;
namespace controls = core::controls;

constexpr const char* kLayer = "_layer_";
constexpr const char* kSurface = "mainmenu_load";

std::vector<Widget> visible_children(Widget w) {
  std::vector<Widget> out;
  for (Widget k : game::children(w))
    if (!game::hidden(k)) out.push_back(k);
  return out;
}

template <class Is>
Widget first(Widget w, Is is, int depth = 0) {
  if (depth > 40 || game::hidden(w)) return nullptr;
  if (is(w)) return w;
  for (Widget k : game::children(w))
    if (Widget found = first(k, is, depth + 1)) return found;
  return nullptr;
}

bool under(Widget w, Widget ancestor) {
  int guard = 0;
  for (Widget p = w; p && guard < 80; p = game::parent(p), guard++)
    if (p == ancestor) return true;
  return false;
}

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
  const Widget info = game::is_widget(surface) ? game::find(surface, "load_info") : nullptr;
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

class LoadGameScreen : public core::Screen {
 public:
  std::string_view key() const override { return "load_game"; }
  bool is_active() override { return showing(kLayer, kSurface).widget != nullptr; }
  int layer() const override { return 1; }
  bool wrap() const override { return true; }
  std::string screen_name() const override {
    const game::Surface s = showing(kLayer, kSurface);
    if (!game::is_widget(s.widget)) return {};
    const Widget title = game::find(s.widget, "header_text");
    return title ? game::label_of(title) : std::string();
  }
  // Escape is the shortcut of the screen's own Back button: the game answers it.
  std::vector<core::ScreenAction> actions() override {
    return {{std::string(core::action_ids::Back), [] { game::keys::pass_to_game(game::keys::Escape); }}};
  }

  void build(core::GraphBuilder& b) override {
    surface_ = showing(kLayer, kSurface);
    const Widget root = surface_.widget;
    if (!game::is_widget(root)) return;
    const Widget list = first(root, [](Widget w) { return game::is_scroll_area(w); });
    const Widget info = game::find(root, "load_info");
    const int frame = current_frame();

    // ---- the saves ----
    if (list) {
      b.begin_stop("saves");
      const std::string base = game::path(root, list);
      for (game::Item& item : game::items(list)) {
        if (item.kind != game::Kind::Button) continue;
        item.key = base + item.key;
        // What the small pictures beside the name say (a cloud save, one that needs mods...) is read after the
        // row, where a tooltip is: nearly every save has some, and the name must come first and fast.
        RowExtras extras;
        extras.description = save_flags(item, frame);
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
    }

    // ---- the selected save, line by line; then what can be done with it ----
    if (info) {
      b.begin_stop("details");
      const std::string base = game::path(root, info);
      for (game::Item& item : game::items(info)) {
        if (item.kind != game::Kind::Text) continue;   // the coat of arms and the portrait are pictures
        item.key = base + item.key;
        b.add_item(ItemNodes::id(item, "load:"), nodes_.node(surface_, item, item.label));
      }
    }
    for (const char* name : {"delete_button", "load_button"})
      if (const Widget button = game::find(root, name)) {
        game::Item item = game::describe(button, game::path(root, button));
        b.begin_stop(core::Key(name));
        b.add_item(ItemNodes::id(item, "load:"), nodes_.node(surface_, item, nodes_.label(item, frame)));
      }

    // ---- the screen's own controls: Show Invalid Savegames, Back, Delete All ----
    for (game::Item& item : game::items(root)) {
      if (!item.button) continue;
      const std::string n = game::name(item.widget);
      if (n == "delete_button" || n == "load_button") continue;
      if ((list && under(item.widget, list)) || (info && under(item.widget, info))) continue;
      b.begin_stop(core::Key("control:" + item.key));
      b.add_item(ItemNodes::id(item, "load:"), nodes_.node(surface_, item, nodes_.label(item, frame)));
    }
  }

 private:
  // The small pictures beside a save's name: an Ironman save, an invalid one, one that needs mods or another
  // version, one that cannot earn achievements. Each says what it means in its tooltip; the cloud has none, and
  // the game's own word for it is used.
  std::string save_flags(const game::Item& row, int frame) {
    const Widget name = game::find(row.widget, "name");
    const Widget holder = name ? game::parent(name) : nullptr;
    if (!holder) return {};
    std::vector<std::string> flags;
    int index = 0;
    for (Widget k : visible_children(holder)) {
      index++;
      if (game::is_text(k) || game::name(k) == "expander") continue;
      std::string said;
      for (const std::string& line : nodes_.tip_lines(row.key + ":flag" + std::to_string(index), tip_source(k), frame))
        said += (said.empty() ? "" : loc::current().punctuation().list) + line;
      if (said.empty() && game::name(k) == "cloud_save_icon") said = game::speakable(game::localize("LOAD_CLOUDSAVE_TOOLTIP"));
      if (!said.empty()) flags.push_back(std::move(said));
    }
    std::string out;
    for (const std::string& f : flags) out += (out.empty() ? "" : loc::current().punctuation().list) + f;
    return out;
  }
  // The Ironman picture sits inside a holder that carries no tooltip itself.
  static Widget tip_source(Widget k) {
    const std::vector<Widget> inner = visible_children(k);
    return inner.size() == 1 ? inner[0] : k;
  }

  ItemNodes nodes_{*this};
  game::Surface surface_;
};

}  // namespace

void register_load_game(core::ScreenManager& screens) {
  claim(kLayer, kSurface);
  screens.register_screen(std::make_unique<LoadGameScreen>());
}

}  // namespace ck3::app
