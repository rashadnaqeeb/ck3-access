#pragma once
// The launcher's state and every action its windows offer, engine-free: both apps (src/launcher/mac, src/launcher/win)
// only draw this and pass keys to it. Words come from the locale's "launcher" table (locale/<language>/launcher.json).
#include <cstddef>
#include <string>
#include <vector>

#include "launcher/model.h"

namespace ck3::launcher {

// Where a test points the launcher instead of the real installation (the self-test's made-up world).
struct Overrides {
  fs::path game_dir, user_dir, workshop_dir;
};

// Finds the game through Steam's files under `steam_roots`, reads the launcher's settings, and works out the user and
// Workshop folders. Returns an empty string, or what to tell the player (localized).
std::string discover(Install& install, const std::vector<fs::path>& steam_roots, const fs::path& home,
                     const fs::path& documents, const Overrides& overrides);

// The game's language from <user>/pdx_settings.txt, applied to the localizer (English when unknown).
void follow_game_language(const Install& install);

// The launcher's own words: loc's "launcher" table.
std::string text(std::string_view key);
std::string text(std::string_view key, const std::vector<std::pair<std::string, std::string>>& vars);

class Session {
 public:
  enum class List { ActiveDlc, InactiveDlc, ActiveMods, InactiveMods };

  // Reads what is installed and the playsets. With no playsets file, the first playset is what dlc_load.json says (so
  // what Paradox's launcher last used carries over). A playsets file that cannot be read is renamed aside and `notice`
  // says so.
  void load(const Install& install);
  const Install& install() const { return install_; }
  // Something to tell the player once, after load (empty when there is nothing).
  std::string notice;

  // The main window's lines.
  std::string game_label() const;
  std::string playset_label() const;
  std::string dlc_label() const;
  std::string mods_label() const;

  // The lists. A mod's line says when it is for another version of the game, or not installed.
  std::vector<ListEntry> entries(List list) const;
  std::vector<std::string> labels(List list) const;
  std::string label(List list, const ListEntry& e) const;
  static bool is_mods(List list) { return list == List::ActiveMods || list == List::InactiveMods; }
  static List other(List list);
  // Moves entry `index` of `list` to the other list (a mod switched on goes to the bottom of the load order). Returns
  // the row to select in `list` afterwards: the same index, or the last row, or -1 when the list is now empty.
  int toggle(List list, std::size_t index);
  // Moves an active mod; returns where it is now.
  std::size_t move_mod(std::size_t from, std::size_t to);
  // "3 of 7", for after a move.
  std::string position_label(std::size_t index, std::size_t count) const;

  // Playsets.
  const Playsets& playsets() const { return playsets_; }
  void select_playset(std::size_t index);
  // These return an empty string, or what to tell the player (localized).
  std::string create_playset(std::string_view name);
  std::string rename_playset(std::size_t index, std::string_view name);
  std::string delete_playset(std::size_t index);
  std::string suggested_name() const;

  // Saves the playsets file. Empty, or what to tell the player.
  std::string save();
  // Writes what the game reads for the current playset. Empty, or what to tell the player.
  std::string prepare_play();

 private:
  Playset& current() { return playsets_.list[playsets_.current]; }
  const Playset& current() const { return playsets_.list[playsets_.current]; }
  Install install_;
  std::vector<DlcInfo> dlcs_;
  std::vector<ModInfo> mods_;
  Playsets playsets_;
  bool save_blocked_ = false;  // the playsets file is there but could not be read or kept aside: never overwritten
};

}  // namespace ck3::launcher
