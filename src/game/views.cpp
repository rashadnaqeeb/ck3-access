// views.h: the views' windows, through the game binding (game/binding.h). No offset and no symbol spelling lives here.
#include "game/views.h"

#include <string>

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

std::optional<Widget> frontend(std::string_view cls) {
  const binding::Table& t = binding::table();
  if (!t.rules.interface) return std::nullopt;
  void* idler = nullptr;
  if (!read(t.rules.interface(), t.at.app_idler, &idler) || !idler) return std::nullopt;
  if (binding::class_name(idler) != "CFrontendInterfaceIdler") return std::nullopt;   // the front end is not up
  void *gfx = nullptr, *handler = nullptr;
  if (!read(idler, t.at.frontend_idler_gfx, &gfx) || !read(gfx, t.at.idler_gfx_handler, &handler) || !handler)
    return std::nullopt;
  for (int i = 0; i < t.at.frontend_view_count; ++i) {
    void* view = nullptr;
    if (!binding::known(t.at.frontend_views) ||
        !read(handler, t.at.frontend_views + static_cast<size_t>(i) * sizeof(void*), &view) || !view)
      continue;
    if (binding::class_name(view) == cls) return widget_of(view);
  }
  return std::nullopt;
}

// The in-game view of class `cls`, checked.
const void* ingame_view(std::string_view cls) {
  const binding::Table& t = binding::table();
  if (!t.toasts.ingame_handler || !binding::known(t.at.ingame_views)) return nullptr;
  const void* handler = binding::ingame_handler();
  for (size_t i = 0; handler && i < t.at.window_view_count; ++i) {
    if (cls != t.at.window_views[i].cls) continue;
    void* view = nullptr;
    if (!read(handler, t.at.ingame_views + static_cast<size_t>(t.at.window_views[i].view) * sizeof(void*), &view)) return nullptr;
    return view && binding::class_name(view) == cls ? view : nullptr;
  }
  return nullptr;
}

std::optional<bool> traits_read() {
  int limit = -1;
  if (!read(ingame_view("CCharacterWindow"), binding::table().at.character_traits_limit, &limit) || limit < 0)
    return std::nullopt;
  return limit == 0;
}

std::optional<Widget> window_read(std::string_view cls) {
  const binding::Table& t = binding::table();
  if (!binding::known(t.at.view_widget)) return std::nullopt;
  if (t.toasts.ingame_handler && binding::known(t.at.ingame_views))
    if (binding::ingame_handler()) {
      const void* view = ingame_view(cls);
      return view ? widget_of(view) : std::nullopt;
    }
  return frontend(cls);
}

}  // namespace

bool init(const Services* sv) {
  g_sv = sv;
  return true;
}

std::optional<bool> character_traits_expanded() {
  return record::kept("views.traits_expanded", nullptr, "", traits_read());
}

std::optional<Widget> window(std::string_view cls) {
  const std::optional<Widget> w = window_read(cls);
  // for the replay: the window itself (a snapshot names it by its place in the tree, not by its name, which a mod
  // may change), true; false for no window; nothing to say, null
  if (record::on()) record::kept("views.window", w && *w ? *w : nullptr, cls, w ? std::optional<bool>(*w != nullptr) : std::nullopt);
  return w;
}

}  // namespace ck3::game::views
