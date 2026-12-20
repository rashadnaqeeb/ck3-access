// views.h: the views' windows, through the game binding (game/binding.h). No offset and no symbol spelling lives here.
#include "game/views.h"

#include <string>
#include <vector>

#include "game/binding.h"
#include "game/record.h"
#include "host.h"

namespace ck3::game::views {
namespace {

const Services* g_sv = nullptr;

template <class T>
bool read(const void* base, size_t offset, T* out) {
  return g_sv && base && binding::known(offset) && g_sv->read(static_cast<const char*>(base) + offset, out, sizeof(T));
}

// The view's window, once the view is known to be of its class.
std::optional<Widget> widget_of(const void* view) {
  void* w = nullptr;
  if (!read(view, binding::table().at.view_widget, &w)) return std::nullopt;
  return w;
}

// The front end's handler, while the front end is up.
const void* frontend_handler() {
  const binding::Table& t = binding::table();
  if (!t.rules.interface) return nullptr;
  void* idler = nullptr;
  if (!read(t.rules.interface(), t.at.app_idler, &idler) || !idler) return nullptr;
  if (binding::class_name(idler) != "CFrontendInterfaceIdler") return nullptr;   // the front end is not up
  void *gfx = nullptr, *handler = nullptr;
  if (!read(idler, t.at.frontend_idler_gfx, &gfx) || !read(gfx, t.at.idler_gfx_handler, &handler)) return nullptr;
  return handler;
}

// The front end's view of class `cls`.
const void* frontend_view(std::string_view cls) {
  const binding::Table& t = binding::table();
  const void* handler = frontend_handler();
  for (int i = 0; handler && binding::known(t.at.frontend_views) && i < t.at.frontend_view_count; ++i) {
    void* view = nullptr;
    if (read(handler, t.at.frontend_views + static_cast<size_t>(i) * sizeof(void*), &view) && view &&
        binding::class_name(view) == cls)
      return view;
  }
  return nullptr;
}

// The in-game view of class `cls`, checked.
const void* ingame_view(std::string_view cls) {
  const binding::Table& t = binding::table();
  if (!binding::known(t.at.ingame_views)) return nullptr;
  const void* handler = binding::ingame_handler();
  for (size_t i = 0; handler && i < t.at.window_view_count; ++i) {
    if (cls != t.at.window_views[i].cls) continue;
    void* view = nullptr;
    if (!read(handler, t.at.ingame_views + static_cast<size_t>(t.at.window_views[i].view) * sizeof(void*), &view)) return nullptr;
    return view && binding::class_name(view) == cls ? view : nullptr;
  }
  return nullptr;
}

}  // namespace

std::vector<std::string_view> ingame_classes() {
  const binding::Table& t = binding::table();
  std::vector<std::string_view> out;
  for (size_t i = 0; i < t.at.window_view_count; ++i) out.push_back(t.at.window_views[i].cls);
  return out;
}

namespace {

// The object a member of `from` points at, if it is of class `cls` (null `from`, an unknown offset: null).
const void* pointee(const void* from, size_t offset, std::string_view cls) {
  void* p = nullptr;
  if (!from || !read(from, offset, &p) || !p) return nullptr;
  return cls.empty() || binding::class_name(p) == cls ? p : nullptr;
}
// An object inside `from` (not a pointer: a member object), if it is of class `cls`.
const void* inside(const void* from, size_t offset, std::string_view cls) {
  if (!from || !binding::known(offset)) return nullptr;
  const void* p = static_cast<const char*>(from) + offset;
  return binding::class_name(p) == cls ? p : nullptr;
}

std::optional<bool> traits_read() {
  int limit = -1;
  if (!read(ingame_view("CCharacterWindow"), binding::table().at.character_traits_limit, &limit) || limit < 0)
    return std::nullopt;
  return limit == 0;
}

// The pop-up handler of the interface that is up (CMessagePopupHandler, in the idler's gfx: the in-game one's, or the
// front end's), or null when it cannot be found; `has` false when no interface that keeps one is up.
const void* popup_handler(bool& has) {
  const binding::Table& t = binding::table();
  const binding::Layout& at = t.at;
  has = true;
  void* idler = nullptr;
  if (!t.rules.interface || !read(t.rules.interface(), at.app_idler, &idler) || !idler) return nullptr;
  if (binding::ingame_handler())   // CMessagePopupHandler has no virtual table to check
    return pointee(pointee(idler, at.ingame_idler_gfx, "CIngameInterfaceIdlerGfx"), at.ingame_gfx_popups, "");
  if (binding::class_name(idler) == "CFrontendInterfaceIdler")
    return pointee(pointee(idler, at.frontend_idler_gfx, "CFrontendInterfaceIdlerGfx"), at.frontend_gfx_popups, "");
  has = false;   // loading, or no interface yet
  return nullptr;
}

// Every pop-up the handler keeps (its array of CUpdateable*: NPopups::AddToCurrentHandler,
// CMessagePopupHandler::SpawnEventWindow), or nullopt when it cannot be read.
std::optional<std::vector<const void*>> popups(const void* handler) {
  const binding::Layout& at = binding::table().at;
  void** data = nullptr;
  int count = 0;
  if (!binding::known(at.popups_events) || !binding::known(at.pdx_array_count) || !read(handler, at.popups_events, &data) ||
      !read(handler, at.popups_events + at.pdx_array_count, &count) || count < 0 || count > 64)
    return std::nullopt;
  std::vector<const void*> out;
  for (int i = 0; i < count; ++i) {
    void* p = nullptr;
    if (read(data, static_cast<size_t>(i) * sizeof(void*), &p) && p) out.push_back(p);
  }
  return out;
}

// A pop-up's window (its base's view widget, at `offset`), added to `out` when it has one.
void add_window(const void* popup, size_t offset, std::vector<Widget>& out) {
  void* w = nullptr;
  if (popup && read(popup, offset, &w) && w) out.push_back(w);
}

// The event windows: the in-game pop-up handler's CEventWindows (CMessagePopupHandler::SpawnEventWindow), and a
// full-screen event's CSplashWindow, kept apart.
std::optional<std::vector<Widget>> event_windows() {
  const binding::Layout& at = binding::table().at;
  if (!binding::known(at.event_window_widget) || !binding::known(at.popups_splash)) return std::nullopt;
  if (!binding::ingame_handler()) return std::vector<Widget>{};   // no game: no event
  bool has = false;
  const void* handler = popup_handler(has);
  const auto all = handler ? popups(handler) : std::nullopt;
  if (!all) return std::nullopt;
  std::vector<Widget> out;
  for (const void* p : *all)
    if (binding::class_name(p) == "CEventWindow") add_window(p, at.event_window_widget, out);
  add_window(pointee(handler, at.popups_splash, "CSplashWindow"), at.event_window_widget, out);
  return out;
}

// The small dialogs (CGameDialog and the classes below it: a confirmation, an information, Rename), in the game and in
// the front end: the pop-up handler keeps every one the game makes (NPopups::AddToCurrentHandler).
std::optional<std::vector<Widget>> dialog_windows() {
  const binding::Layout& at = binding::table().at;
  if (!binding::known(at.dialog_widget)) return std::nullopt;
  bool has = false;
  const void* handler = popup_handler(has);
  if (!handler) return has ? std::nullopt : std::optional<std::vector<Widget>>(std::vector<Widget>{});
  const auto all = popups(handler);
  if (!all) return std::nullopt;
  std::vector<Widget> out;
  for (const void* p : *all)
    if (binding::is_dialog(p)) add_window(p, at.dialog_widget, out);
  return out;
}

// One window or none, as a list.
std::optional<std::vector<Widget>> one(const void* object) {
  if (!object) return std::nullopt;
  const std::optional<Widget> w = widget_of(object);
  if (!w) return std::nullopt;
  return *w ? std::vector<Widget>{*w} : std::vector<Widget>{};
}

std::optional<std::vector<Widget>> windows_read(std::string_view id) {
  const binding::Table& t = binding::table();
  const binding::Layout& at = t.at;
  if (!binding::known(at.view_widget)) return std::nullopt;
  const void* app = t.rules.interface ? t.rules.interface() : nullptr;
  const bool in_game = binding::ingame_handler() != nullptr;
  if (id == "events") return event_windows();
  if (id == "dialogs") return dialog_windows();
  if (id == "settings")
    return one(in_game ? pointee(ingame_view("CPauseMenu"), at.pause_menu_settings, "CJominiSettingsWindow")
                       : pointee(frontend_view("CFrontEndMainView"), at.main_view_settings, "CJominiSettingsWindow"));
  if (id == "game_rules") return one(pointee(app, at.interface_game_rules, "CJominiGameRulesGui"));
  if (id == "encyclopedia") return one(pointee(app, at.interface_encyclopedia, "CJominiEncyclopedia"));
  if (id == "achievements")   // CJominiAchievementUI has no virtual table: its window is checked
    return one(pointee(pointee(app, at.interface_achievements, ""), at.achievements_window, "CJominiAchievementWindow"));
  if (id == "potential_councillor")   // a member of the Council window's object, not a view of the handler's
    return one(inside(ingame_view("CCouncilWindow"), at.council_potential, "CPotentialCouncillorWindow"));
  if (id == "join_game")
    return one(inside(frontend_view("CJominiFrontEndMultiplayerView"), at.mp_view_server_browser, "CJominiServerBrowserGui"));
  if (id == "lobby") {
    const void* handler = binding::ingame_handler();
    return one(handler && binding::known(at.handler_mp)
                   ? pointee(static_cast<const char*>(handler) + at.handler_mp, at.mp_lobby, "CJominiMultiplayerLobbyView")
                   : nullptr);
  }
  if (id == "account")   // CAccountStatusWidget has no virtual table: the login view is checked
    return one(in_game ? pointee(binding::ingame_handler(), at.handler_login, "CLoginView")
                       : pointee(pointee(frontend_view("CFrontEndMainView"), at.main_view_account, ""), at.account_login, "CLoginView"));
  // a view of one of the two handlers', by its class
  return one(in_game ? ingame_view(id) : frontend_view(id));
}

}  // namespace

bool init(const Services* sv) {
  g_sv = sv;
  return true;
}

std::optional<bool> character_traits_expanded() {
  return record::kept("views.traits_expanded", nullptr, "", traits_read());
}

std::optional<std::vector<Widget>> windows(std::string_view id) {
  const std::optional<std::vector<Widget>> w = windows_read(id);
  // for the replay: each window itself (a snapshot names it by its place in the tree, not by its name, which a mod
  // may change), true; none: false about nothing; nothing to say: null
  if (record::on()) {
    if (!w) record::kept("views.window", nullptr, id, std::optional<bool>());
    else if (w->empty()) record::kept("views.window", nullptr, id, std::optional<bool>(false));
    for (const Widget x : w ? *w : std::vector<Widget>{}) record::kept("views.window", x, id, std::optional<bool>(true));
  }
  return w;
}

std::optional<Widget> window(std::string_view id) {
  const std::optional<std::vector<Widget>> w = windows(id);
  if (!w) return std::nullopt;
  return w->empty() ? nullptr : w->front();
}

}  // namespace ck3::game::views
