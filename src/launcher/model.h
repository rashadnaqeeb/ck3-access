#pragma once
// The launcher's engine-free half: what is installed, the player's playsets, and the files the game reads at start.
// No platform header and no game type: the Mac app (src/launcher/mac) and the Windows app (src/launcher/win) are thin
// windows over this, and tests/launcher_tests.cpp covers it.
//
// What the game reads (Mac 1.21.0, CDLCManager::Initialize and InitializeMods, read statically; the order verified in
// the running game 2026-11-19, docs/game-facts.md "Mods and DLC at start"):
// - <user folder>/dlc_load.json, a JSON object; only its arrays "enabled_mods" and "disabled_dlcs" are read.
// - disabled_dlcs: each DLC's descriptor path relative to the game's game/ folder ("dlc/dlc001_preorder/dlc001.dlc").
// - every <user folder>/mod/*.mod is parsed; enabled_mods names the ones that are on ("mod/ugc_2216850785.mod"), and
//   the LAST one listed is mounted last and wins a conflict. A descriptor needs a name and a path (or archive).
// - A Workshop mod is reached through a descriptor of its own in mod/, ugc_<id>.mod, which Paradox's launcher writes
//   from the mod's descriptor.mod plus the folder it is in. That is what this launcher writes too, on every Play
//   (the path differs per machine, and a user folder can be shared between two).
#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ck3::launcher {

namespace fs = std::filesystem;

// UTF-8 strings to and from paths (on Windows a plain std::string would be read in the ANSI code page).
fs::path path_from_utf8(std::string_view utf8);
std::string path_to_utf8(const fs::path& p);
// With forward slashes, as Paradox's files write paths on both platforms.
std::string path_to_generic_utf8(const fs::path& p);

// ---- JSON: enough for dlc_load.json, the launcher's settings and the playsets file ----
struct Json {
  enum class Type { Null, Bool, Number, String, Array, Object };
  Type type = Type::Null;
  bool boolean = false;
  double number = 0;
  std::string string;
  std::vector<Json> array;
  std::vector<std::pair<std::string, Json>> object;  // in file order

  static Json make_string(std::string s);
  static Json make_array();
  static Json make_object();
  const Json* get(std::string_view key) const;  // object member, or null
  // The member's text when it is a string, else `fallback`.
  std::string get_string(std::string_view key, std::string fallback = {}) const;
  void set(std::string key, Json value);  // object: replaces a member of that name or appends one
};
bool parse_json(std::string_view text, Json& out, std::string& error);
// Indented by two spaces, UTF-8 written as is, control characters escaped.
std::string write_json(const Json& value);

// ---- Paradox script (descriptors, .dlc files, pdx_settings.txt): top-level assignments ----
struct ScriptEntry {
  std::string key;                // unquoted
  std::string value;              // a quoted value unquoted; a bareword as is; a block's inner text
  bool block = false;
  std::size_t begin = 0, end = 0;  // the assignment's bytes in the text, key to end of value
};
std::vector<ScriptEntry> parse_script(std::string_view text);
// The first top-level value of that key that is not a block, or empty.
std::string script_value(std::string_view text, std::string_view key);
// A string as a quoted script value.
std::string quote_script(std::string_view text);

// ---- descriptors ----
struct Descriptor {
  std::string name, version, supported_version, path, archive, remote_file_id;
};
Descriptor parse_descriptor(std::string_view text);
// What goes into <user>/mod/ugc_<id>.mod for a Workshop mod: its own descriptor with every top-level path and
// archive removed (some authors' files carry the folder on their own machine), remote_file_id added when missing,
// and path set to `folder` (forward slashes). A UTF-8 byte-order mark is dropped.
std::string user_descriptor_for_workshop(std::string_view source, std::string_view folder, std::string_view id);

// Whether a mod made for `supported` ("1.20.*", "1.21.0", "1.*") is for the game version `game` ("1.21.0"): the
// major and minor numbers must match, a "*" matching anything. Empty `supported` (no claim) counts as matching.
bool supports_game_version(std::string_view supported, std::string_view game);

// ---- the installation ----
inline constexpr std::string_view kSteamAppId = "1158310";

struct Install {
  fs::path game_dir;      // ...steamapps/common/Crusader Kings III
  fs::path user_dir;      // Documents/Paradox Interactive/Crusader Kings III
  fs::path workshop_dir;  // ...steamapps/workshop/content/1158310
  std::string game_name;  // the launcher's displayName, "Crusader Kings III"
  std::string version;    // "1.21.0 (Florin)"
  std::string raw_version;  // "1.21.0"
  fs::path exe;           // the game's program
  std::vector<std::string> exe_args;  // what Paradox's launcher passes ("-gdpr-compliant")
};

// steamapps/libraryfolders.vdf: every library's folder.
std::vector<std::string> parse_library_folders(std::string_view vdf);
// steamapps/appmanifest_1158310.acf: the "installdir" value.
std::string parse_install_dir(std::string_view acf);
// The game's folder from Steam's own files under each root, the first library that has it.
std::optional<fs::path> find_game_dir(const std::vector<fs::path>& steam_roots);
// The Workshop folder of the library the game is in.
fs::path workshop_dir_for(const fs::path& game_dir);
// Fills name, versions, exe and arguments from <game>/launcher/launcher-settings.json, and returns the raw
// gameDataPath ("~/Documents/...", "%USER_DOCUMENTS%/..."). False and `error` when the file is missing or broken.
bool read_launcher_settings(const fs::path& game_dir, Install& install, std::string& data_path, std::string& error);
// "~/" becomes `home`, "%USER_DOCUMENTS%" becomes `documents`.
fs::path expand_data_path(std::string_view data_path, const fs::path& home, const fs::path& documents);
// pdx_settings.txt's language ("l_english" -> "english"), wherever its block is (the game nests it in "System"), or
// empty.
std::string language_from_settings(std::string_view pdx_settings);

struct DlcInfo {
  std::string key;   // "dlc/dlc001_preorder/dlc001.dlc"
  std::string name;  // from the .dlc file
};
struct ModInfo {
  std::string key;                // "mod/ugc_<id>.mod", or "mod/<file>.mod" for a local mod
  std::string name;
  std::string supported_version;
  bool workshop = false;
  std::string workshop_id;
  fs::path folder;                // the mod's own files
  fs::path source_descriptor;     // a Workshop mod's descriptor.mod (or its one .mod file)
  std::vector<std::string> aliases;  // other keys naming the same mod (another tool's descriptor for it in mod/)
};
// Every DLC under <game>/game/dlc, sorted by name.
std::vector<DlcInfo> scan_dlc(const fs::path& game_dir);
// Workshop mods (each folder of workshop_dir with a descriptor and a name) and local mods (<user>/mod/*.mod that are
// not ugc_<digits>.mod, whose path exists), sorted by name.
std::vector<ModInfo> scan_mods(const fs::path& workshop_dir, const fs::path& user_dir);

// ---- playsets ----
struct PlaysetMod {
  std::string key;
  std::string name;  // as it was when added: what a mod no longer installed is called
};
struct Playset {
  std::string name;
  std::vector<PlaysetMod> mods;             // load order: the last wins
  std::vector<std::string> disabled_dlcs;   // keys; a DLC not listed is on (new DLC arrive on)
};
struct Playsets {
  std::vector<Playset> list;
  std::size_t current = 0;
};
bool parse_playsets(std::string_view text, Playsets& out, std::string& error);
std::string write_playsets(const Playsets& playsets);
// A playset holding what an existing dlc_load.json says (the mods it names that are known, in its order, and its
// disabled DLC). Unparseable or absent text gives an empty playset.
Playset playset_from_dlc_load(std::string_view dlc_load, const std::vector<ModInfo>& mods, std::string name);

// Names: trimmed; empty or the same as another playset's (case folded) is refused.
std::string trim(std::string_view s);
bool name_taken(const Playsets& p, std::string_view name, std::optional<std::size_t> except = std::nullopt);
// "Playset 2", "Playset 3"...: the first `pattern` (with {number}) not taken.
std::string unused_name(const Playsets& p, const std::function<std::string(int)>& pattern);

// ---- the two lists a player edits ----
struct ListEntry {
  std::string key;
  std::string name;
  bool installed = true;
  std::string supported_version;  // mods only
};
std::vector<ListEntry> active_dlc(const Playset& p, const std::vector<DlcInfo>& dlcs);
std::vector<ListEntry> inactive_dlc(const Playset& p, const std::vector<DlcInfo>& dlcs);
std::vector<ListEntry> active_mods(const Playset& p, const std::vector<ModInfo>& mods);   // playset order
std::vector<ListEntry> inactive_mods(const Playset& p, const std::vector<ModInfo>& mods); // sorted by name
void set_dlc_active(Playset& p, std::string_view key, bool active);
void activate_mod(Playset& p, const ListEntry& mod);        // to the bottom of the load order
void deactivate_mod(Playset& p, std::string_view key);
// Moves the mod at `from` to `to` (clamped); returns where it ended up.
std::size_t move_mod(Playset& p, std::size_t from, std::size_t to);
std::size_t count_active_dlc(const Playset& p, const std::vector<DlcInfo>& dlcs);
std::size_t count_active_mods(const Playset& p, const std::vector<ModInfo>& mods);  // installed ones
// Sorting key for names: accents and case folded.
std::string sort_key(std::string_view name);

// ---- what Play writes ----
struct FileWrite {
  fs::path path;
  std::string content;
};
struct LaunchPlan {
  std::vector<FileWrite> writes;         // descriptors first, dlc_load.json last
  std::vector<std::string> enabled_mods; // as written
  std::vector<std::string> disabled_dlcs;
};
// Pure apart from reading the Workshop mods' own descriptors. Mods not installed and DLC not present are left out.
bool plan_launch(const Install& install, const Playset& playset, const std::vector<ModInfo>& mods,
                 const std::vector<DlcInfo>& dlcs, LaunchPlan& plan, std::string& error);
// Writes each file whose content differs (to a temporary name, then renamed over), creating folders. The first time it
// runs, the dlc_load.json that was there before (Paradox's launcher's) is kept as <user>/ck3access/dlc_load.before.json
// (an empty file when there was none).
bool apply_launch(const Install& install, const LaunchPlan& plan, std::string& error);

// Where the launcher keeps its own files: <user>/ck3access/.
fs::path own_dir(const Install& install);
fs::path playsets_file(const Install& install);

// Whole-file helpers (binary, UTF-8 as is).
bool read_file(const fs::path& p, std::string& out);
bool write_file_atomic(const fs::path& p, std::string_view content, std::string& error);

}  // namespace ck3::launcher
