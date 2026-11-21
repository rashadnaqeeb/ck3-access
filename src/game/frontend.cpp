// frontend.h: the front end's own state, through the game binding (game/binding.h). No offset and no symbol
// spelling lives here.
#include "game/frontend.h"
#include "game/record.h"

#include "game/binding.h"
#include "host.h"

namespace ck3::game::frontend {
namespace {

const Services* g_sv = nullptr;

template <class T>
bool read(const void* base, size_t offset, T* out) {
  return base && binding::known(offset) && g_sv->read(static_cast<const char*>(base) + offset, out, sizeof(T));
}

}  // namespace

bool init(const Services* sv) {
  g_sv = sv;
  return true;
}

static std::optional<bool> saves_listed_read() {
  const binding::Table& t = binding::table();
  if (!g_sv || !t.rules.interface) return std::nullopt;
  void* app = t.rules.interface();
  void* idler = nullptr;
  if (!read(app, t.at.app_idler, &idler) || !idler) return std::nullopt;
  // The current idler is the front end's only while the front end is up; in a game it is another class.
  if (binding::class_name(idler) != "CFrontendInterfaceIdler") return std::nullopt;
  void *gfx = nullptr, *handler = nullptr, *view = nullptr;
  if (!read(idler, t.at.frontend_idler_gfx, &gfx) || !read(gfx, t.at.idler_gfx_handler, &handler) ||
      !read(handler, t.at.handler_load_view, &view) || !view)
    return std::nullopt;
  unsigned char listed = 0;
  if (!read(view, t.at.load_view_listed, &listed) || listed > 1) return std::nullopt;
  return listed == 1;
}

std::optional<bool> saves_listed() {
  return record::kept("frontend.saves_listed", nullptr, "", saves_listed_read());
}

}  // namespace ck3::game::frontend
