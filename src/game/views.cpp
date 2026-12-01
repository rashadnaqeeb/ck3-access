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

// The event windows: the message pop-up handler's, in the in-game idler's gfx (CMessagePopupHandler::SpawnEventWindow
// keeps each CEventWindow in an array, and a full-screen event's CSplashWindow apart).
std::optional<std::vector<Widget>> event_windows() {
  const binding::Table& t = binding::table();
  const binding::Layout& at = t.at;
  if (!t.rules.interface || !binding::known(at.event_window_widget) || !binding::known(at.popups_events) ||
      !binding::known(at.pdx_array_count))
    return std::nullopt;
  if (!binding::ingame_handler()) return std::vector<Widget>{};   // no game: no event
  void* idler = nullptr;
  if (!read(t.rules.interface(), at.app_idler, &idler) || !idler) return std::nullopt;
  const void* gfx = pointee(idler, at.ingame_idler_gfx, "CIngameInterfaceIdlerGfx");
  const void* popups = pointee(gfx, at.ingame_gfx_popups, "");   // CMessagePopupHandler has no virtual table to check
  if (!popups) return std::nullopt;
  std::vector<Widget> out;
  auto add = [&](const void* window) {
    void* w = nullptr;
    if (window && read(window, at.event_window_widget, &w) && w) out.push_back(w);
  };
  void** data = nullptr;
  int count = 0;
  if (!read(popups, at.popups_events, &data) || !read(popups, at.popups_events + at.pdx_array_count, &count) || count < 0 ||
      count > 64)
    return std::nullopt;
  for (int i = 0; i < count; ++i) {
    void* window = nullptr;
    if (read(data, static_cast<size_t>(i) * sizeof(void*), &window) && window && binding::class_name(window) == "CEventWindow")
      add(window);
  }
  add(pointee(popups, at.popups_splash, "CSplashWindow"));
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
  if (id == "settings")
    return one(in_game ? pointee(ingame_view("CPauseMenu"), at.pause_menu_settings, "CJominiSettingsWindow")
                       : pointee(frontend_view("CFrontEndMainView"), at.main_view_settings, "CJominiSettingsWindow"));
  if (id == "game_rules") return one(pointee(app, at.interface_game_rules, "CJominiGameRulesGui"));
  if (id == "encyclopedia") return one(pointee(app, at.interface_encyclopedia, "CJominiEncyclopedia"));
  if (id == "achievements")   // CJominiAchievementUI has no virtual table: its window is checked
    return one(pointee(pointee(app, at.interface_achievements, ""), at.achievements_window, "CJominiAchievementWindow"));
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
