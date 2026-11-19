#include "launcher/session.h"

#include <algorithm>

#include "core/loc.h"

namespace ck3::launcher {

std::string text(std::string_view key) { return loc::current().format("launcher", key, {}); }
std::string text(std::string_view key, const std::vector<std::pair<std::string, std::string>>& vars) {
  return loc::current().format("launcher", key, vars);
}

std::string discover(Install& install, const std::vector<fs::path>& steam_roots, const fs::path& home,
                     const fs::path& documents, const Overrides& overrides) {
  install = {};
  std::error_code ec;
  if (!overrides.game_dir.empty()) {
    install.game_dir = overrides.game_dir;
  } else if (auto found = find_game_dir(steam_roots)) {
    install.game_dir = *found;
  } else {
    return text("error.no_game");
  }
  std::string data_path, error;
  if (!read_launcher_settings(install.game_dir, install, data_path, error))
    return text("error.settings", {{"reason", error}});
  install.user_dir = !overrides.user_dir.empty() ? overrides.user_dir
                     : !data_path.empty()        ? expand_data_path(data_path, home, documents)
                                                 : documents / "Paradox Interactive" / "Crusader Kings III";
  install.workshop_dir = !overrides.workshop_dir.empty() ? overrides.workshop_dir : workshop_dir_for(install.game_dir);
  if (!fs::is_regular_file(install.exe, ec)) return text("error.no_game");
  return {};
}

void follow_game_language(const Install& install) {
  std::string settings;
  std::string language;
  if (read_file(install.user_dir / "pdx_settings.txt", settings)) language = language_from_settings(settings);
  loc::current().set_language(language.empty() ? std::string(loc::kFallbackLanguage) : language);
}

void Session::load(const Install& install) {
  install_ = install;
  dlcs_ = scan_dlc(install.game_dir);
  mods_ = scan_mods(install.workshop_dir, install.user_dir);
  playsets_ = {};
  notice.clear();
  const fs::path file = playsets_file(install);
  std::error_code ec;
  std::string body, error;
  bool loaded = false;
  save_blocked_ = false;
  if (fs::exists(file, ec)) {
    if (!read_file(file, body)) {
      // There, but not readable now (locked, no permission): never overwritten by this session.
      save_blocked_ = true;
      notice = text("error.playsets_save", {{"reason", path_to_utf8(file)}});
    } else if (parse_playsets(body, playsets_, error)) {
      loaded = true;
    } else {
      fs::path aside = file;
      aside.replace_extension(".unreadable.json");
      for (int n = 2; fs::exists(aside, ec); n++) {
        aside = file;
        aside.replace_extension(".unreadable-" + std::to_string(n) + ".json");
      }
      fs::rename(file, aside, ec);
      if (ec) {
        save_blocked_ = true;  // it could not be kept aside, so it is not written over either
        notice = text("error.playsets_save", {{"reason", path_to_utf8(file) + ": " + ec.message()}});
      } else {
        notice = text("error.playsets_broken", {{"file", path_to_utf8(aside)}});
      }
      playsets_ = {};
    }
  }
  if (playsets_.list.empty()) {
    std::string dlc_load;
    if (!loaded) read_file(install.user_dir / "dlc_load.json", dlc_load);
    playsets_.list.push_back(playset_from_dlc_load(dlc_load, mods_, text("playsets.default_name")));
    playsets_.current = 0;
  }
  if (playsets_.current >= playsets_.list.size()) playsets_.current = 0;
}

std::string Session::game_label() const {
  if (install_.version.empty()) return install_.game_name;
  return text("main.game", {{"name", install_.game_name}, {"version", install_.version}});
}
std::string Session::playset_label() const { return text("main.playset", {{"name", current().name}}); }
std::string Session::dlc_label() const {
  return text("main.dlc", {{"active", std::to_string(count_active_dlc(current(), dlcs_))},
                           {"total", std::to_string(dlcs_.size())}});
}
std::string Session::mods_label() const {
  return text("main.mods", {{"active", std::to_string(count_active_mods(current(), mods_))},
                            {"total", std::to_string(mods_.size())}});
}

std::vector<ListEntry> Session::entries(List list) const {
  switch (list) {
    case List::ActiveDlc: return active_dlc(current(), dlcs_);
    case List::InactiveDlc: return inactive_dlc(current(), dlcs_);
    case List::ActiveMods: return active_mods(current(), mods_);
    case List::InactiveMods: return inactive_mods(current(), mods_);
  }
  return {};
}

std::string Session::label(List list, const ListEntry& e) const {
  if (!is_mods(list)) return e.name;
  if (!e.installed) return text("mods.missing", {{"name", e.name}});
  if (trim(e.supported_version).empty()) return e.name;  // the mod makes no claim
  if (!supports_game_version(e.supported_version, install_.raw_version))
    return text("mods.outdated", {{"name", e.name}, {"version", e.supported_version}});
  return text("mods.current", {{"name", e.name}});
}

std::vector<std::string> Session::labels(List list) const {
  std::vector<std::string> out;
  for (const ListEntry& e : entries(list)) out.push_back(label(list, e));
  return out;
}

Session::List Session::other(List list) {
  switch (list) {
    case List::ActiveDlc: return List::InactiveDlc;
    case List::InactiveDlc: return List::ActiveDlc;
    case List::ActiveMods: return List::InactiveMods;
    case List::InactiveMods: return List::ActiveMods;
  }
  return list;
}

int Session::toggle(List list, std::size_t index) {
  const std::vector<ListEntry> rows = entries(list);
  if (index >= rows.size()) return rows.empty() ? -1 : static_cast<int>(rows.size() - 1);
  const ListEntry& e = rows[index];
  switch (list) {
    case List::ActiveDlc: set_dlc_active(current(), e.key, false); break;
    case List::InactiveDlc: set_dlc_active(current(), e.key, true); break;
    case List::ActiveMods: deactivate_mod(current(), e.key); break;
    case List::InactiveMods: activate_mod(current(), e); break;
  }
  const std::size_t left = rows.size() - 1;
  if (left == 0) return -1;
  return static_cast<int>(std::min(index, left - 1));
}

std::size_t Session::move_mod(std::size_t from, std::size_t to) { return launcher::move_mod(current(), from, to); }

std::string Session::position_label(std::size_t index, std::size_t count) const {
  return text("list.position", {{"index", std::to_string(index + 1)}, {"count", std::to_string(count)}});
}

void Session::select_playset(std::size_t index) {
  if (index < playsets_.list.size()) playsets_.current = index;
}

std::string Session::create_playset(std::string_view name) {
  const std::string n = trim(name);
  if (n.empty()) return text("playsets.name_empty");
  if (name_taken(playsets_, n)) return text("playsets.name_taken", {{"name", n}});
  playsets_.list.push_back({n, {}, {}});
  playsets_.current = playsets_.list.size() - 1;
  return {};
}

std::string Session::rename_playset(std::size_t index, std::string_view name) {
  if (index >= playsets_.list.size()) return {};
  const std::string n = trim(name);
  if (n.empty()) return text("playsets.name_empty");
  if (name_taken(playsets_, n, index)) return text("playsets.name_taken", {{"name", n}});
  playsets_.list[index].name = n;
  return {};
}

std::string Session::delete_playset(std::size_t index) {
  if (index >= playsets_.list.size()) return {};
  if (playsets_.list.size() == 1) return text("playsets.only_one");
  playsets_.list.erase(playsets_.list.begin() + static_cast<std::ptrdiff_t>(index));
  if (playsets_.current > index || playsets_.current >= playsets_.list.size())
    playsets_.current = playsets_.current > 0 ? playsets_.current - 1 : 0;
  return {};
}

std::string Session::suggested_name() const {
  return unused_name(playsets_, [](int n) { return text("playsets.numbered_name", {{"number", std::to_string(n)}}); });
}

std::string Session::save() {
  if (save_blocked_) return {};  // told once, at start
  std::string error;
  if (!write_file_atomic(playsets_file(install_), write_playsets(playsets_), error))
    return text("error.playsets_save", {{"reason", error}});
  return {};
}

std::string Session::prepare_play() {
  if (std::string e = save(); !e.empty()) return e;
  // What is installed may have changed since the window opened (Steam downloading a mod).
  dlcs_ = scan_dlc(install_.game_dir);
  mods_ = scan_mods(install_.workshop_dir, install_.user_dir);
  LaunchPlan plan;
  std::string error;
  if (!plan_launch(install_, current(), mods_, dlcs_, plan, error) || !apply_launch(install_, plan, error))
    return text("error.write", {{"reason", error}});
  return {};
}

}  // namespace ck3::launcher
