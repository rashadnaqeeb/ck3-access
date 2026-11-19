#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>

#include "launcher/model.h"

using namespace ck3::launcher;

namespace {

// A fresh folder under the system's temporary folder, removed again at the end of the test.
struct TempDir {
  fs::path root;
  TempDir() {
    static std::atomic<int> n{0};
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    root = fs::temp_directory_path() / ("ck3access-launcher-test-" + std::to_string(stamp) + "-" + std::to_string(n++));
    fs::create_directories(root);
  }
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

void put(const fs::path& p, std::string_view text) {
  fs::create_directories(p.parent_path());
  std::ofstream f(p, std::ios::binary);
  f.write(text.data(), static_cast<std::streamsize>(text.size()));
}

std::string get(const fs::path& p) {
  std::string s;
  REQUIRE(read_file(p, s));
  return s;
}

}  // namespace

TEST_CASE("launcher JSON: parses what the game and Paradox write, and writes it back") {
  Json j;
  std::string err;
  REQUIRE(parse_json("\xEF\xBB\xBF{\"enabled_mods\": [\"mod/ugc_1.mod\"], \"disabled_dlcs\": [], \"n\": -1.5e1, "
                     "\"t\": true, \"z\": null, \"s\": \"a\\\"b\\\\c\\u00e9\\ud83d\\ude00\\n\"}",
                     j, err));
  REQUIRE(j.type == Json::Type::Object);
  REQUIRE(j.get("enabled_mods"));
  CHECK(j.get("enabled_mods")->array.size() == 1);
  CHECK(j.get("enabled_mods")->array[0].string == "mod/ugc_1.mod");
  CHECK(j.get("n")->number == -15);
  CHECK(j.get("t")->boolean);
  CHECK(j.get("z")->type == Json::Type::Null);
  CHECK(j.get_string("s") == "a\"b\\c\xC3\xA9\xF0\x9F\x98\x80\n");
  CHECK(j.get_string("missing", "x") == "x");

  Json back;
  REQUIRE(parse_json(write_json(j), back, err));
  CHECK(back.get_string("s") == j.get_string("s"));
  CHECK(back.get("n")->number == -15);
  CHECK(write_json(Json::make_array()) == "[]\n");

  for (const char* bad : {"", "{", "{\"a\" 1}", "[1,]", "{\"a\":1,}", "\"\\x\"", "\"\\ud800\"", "1 2", "{\"a\": tru}"}) {
    Json b;
    std::string why;
    CHECK_FALSE(parse_json(bad, b, why));
    CHECK_FALSE(why.empty());
  }
}

TEST_CASE("Paradox script: top-level assignments, blocks, quoted keys, comments") {
  const std::string text =
      "version=\"1.0\"\n"
      "tags={\n\t\"Gameplay\"\n\tpath=\"inside a block\"\n}\n"
      "# path=\"a comment\"\n"
      "name = \"My \\\"Mod\\\"\"\n"
      "replace_path=\"common/a\"\nreplace_path=\"common/b\"\n"
      "supported_version=1.21.*\n"
      "\"language\"={\n\tversion=0\n\tvalue=\"l_french\"\n}";
  const auto entries = parse_script(text);
  REQUIRE(entries.size() == 7);
  CHECK(entries[0].key == "version");
  CHECK(entries[1].key == "tags");
  CHECK(entries[1].block);
  CHECK(entries[2].key == "name");
  CHECK(entries[2].value == "My \"Mod\"");
  CHECK(entries[3].value == "common/a");
  CHECK(entries[4].value == "common/b");
  CHECK(entries[5].value == "1.21.*");
  CHECK(entries[6].key == "language");
  CHECK(script_value(text, "path").empty());  // only inside a block and in a comment
  CHECK(script_value(text, "name") == "My \"Mod\"");
  CHECK(language_from_settings(text) == "french");
  CHECK(language_from_settings("\"language\"={ version=0 value=\"l_simp_chinese\" }") == "simp_chinese");
  CHECK(language_from_settings("").empty());
  CHECK(quote_script("a\"b\\c") == "\"a\\\"b\\\\c\"");
}

TEST_CASE("a Workshop mod's descriptor in the user folder: the author's path replaced by the real one") {
  const std::string source =
      "\xEF\xBB\xBFversion=\"1.5\"\n"
      "tags={\n\t\"Historical\"\n}\n"
      "name=\"Community Name Packs\"\n"
      "picture=\"thumbnail.png\"\n"
      "supported_version=\"1.5.1.1\"\n"
      "path=\"C:/Users/Mrgcg/Documents/Paradox Interactive/Crusader Kings III/mod/CNP\"\n"
      "remote_file_id=\"2537667619\"";  // no final newline, as some are
  const std::string out = user_descriptor_for_workshop(source, "/Steam/workshop/content/1158310/2537667619", "2537667619");
  CHECK(out ==
        "version=\"1.5\"\n"
        "tags={\n\t\"Historical\"\n}\n"
        "name=\"Community Name Packs\"\n"
        "picture=\"thumbnail.png\"\n"
        "supported_version=\"1.5.1.1\"\n"
        "remote_file_id=\"2537667619\"\n"
        "path=\"/Steam/workshop/content/1158310/2537667619\"\n");
  const Descriptor d = parse_descriptor(out);
  CHECK(d.path == "/Steam/workshop/content/1158310/2537667619");
  CHECK(d.name == "Community Name Packs");

  // remote_file_id added when missing; archive removed; CRLF kept for the lines that stay; a path in a block kept.
  const std::string crlf = "name=\"X\"\r\narchive=\"old.zip\"\r\ntags={ path=\"keep\" }\r\n";
  CHECK(user_descriptor_for_workshop(crlf, "C:/S/1", "1") ==
        "name=\"X\"\r\ntags={ path=\"keep\" }\nremote_file_id=\"1\"\npath=\"C:/S/1\"\n");
  // A path sharing its line with something else: only the assignment goes.
  CHECK(user_descriptor_for_workshop("name=\"Y\" path=\"/old\"\n", "/new", "2") ==
        "name=\"Y\"\nremote_file_id=\"2\"\npath=\"/new\"\n");
  // A folder with a quote in it stays one value.
  CHECK(parse_descriptor(user_descriptor_for_workshop("name=\"Z\"", "/a\"b", "3")).path == "/a\"b");
}

TEST_CASE("a mod's supported_version against the game's version") {
  CHECK(supports_game_version("1.21.*", "1.21.0"));
  CHECK(supports_game_version("1.21.0", "1.21.0"));
  CHECK(supports_game_version("1.21.1.2", "1.21.0"));
  CHECK(supports_game_version("1.*", "1.21.0"));
  CHECK(supports_game_version("1.*.*", "1.21.0"));
  CHECK(supports_game_version("", "1.21.0"));
  CHECK(supports_game_version("1", "1.21.0"));
  CHECK_FALSE(supports_game_version("1.20.*", "1.21.0"));
  CHECK_FALSE(supports_game_version("1.19.0.6", "1.21.0"));
  CHECK_FALSE(supports_game_version("1.2.*", "1.21.0"));
  CHECK_FALSE(supports_game_version("2.*", "1.21.0"));
  CHECK_FALSE(supports_game_version("1.21", ""));
}

TEST_CASE("Steam's library files and the launcher's settings") {
  const std::string vdf =
      "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"C:\\\\Program Files (x86)\\\\Steam\"\n\t\t\"label\"\t\t\"\"\n"
      "\t}\n\t\"1\"\n\t{\n\t\t\"path\"\t\t\"D:\\\\Games\\\\SteamLibrary\"\n\t\t\"apps\"\n\t\t{\n\t\t\t\"1158310\"\t\t\"1\"\n"
      "\t\t}\n\t}\n}\n";
  const auto libs = parse_library_folders(vdf);
  REQUIRE(libs.size() == 2);
  CHECK(libs[0] == "C:\\Program Files (x86)\\Steam");
  CHECK(libs[1] == "D:\\Games\\SteamLibrary");
  CHECK(parse_install_dir("\"AppState\"\n{\n\t\"appid\"\t\t\"1158310\"\n\t\"installdir\"\t\t\"Crusader Kings III\"\n}") ==
        "Crusader Kings III");
  CHECK(parse_install_dir("{}").empty());

  CHECK(expand_data_path("~/Documents/Paradox Interactive/Crusader Kings III", "/Users/p", "/unused") ==
        fs::path("/Users/p/Documents/Paradox Interactive/Crusader Kings III"));
  CHECK(expand_data_path("%USER_DOCUMENTS%/Paradox Interactive/Crusader Kings III", "/unused", "/Docs") ==
        fs::path("/Docs/Paradox Interactive/Crusader Kings III"));

  TempDir t;
  const fs::path steam = t.root / "Steam", lib2 = t.root / "Lib2";
  put(steam / "steamapps" / "libraryfolders.vdf",
      "\"libraryfolders\" { \"0\" { \"path\" \"" + path_to_generic_utf8(steam) + "\" } \"1\" { \"path\" \"" +
          path_to_generic_utf8(lib2) + "\" } }");
  put(lib2 / "steamapps" / "appmanifest_1158310.acf", "\"AppState\" { \"installdir\" \"Crusader Kings III\" }");
  const fs::path game = lib2 / "steamapps" / "common" / "Crusader Kings III";
  CHECK_FALSE(find_game_dir({steam}));  // the manifest names a folder that is not there yet
  fs::create_directories(game);
  const auto found = find_game_dir({t.root / "nothing", steam});
  REQUIRE(found);
  CHECK(fs::equivalent(*found, game));
  CHECK(workshop_dir_for(game) == (lib2 / "steamapps" / "workshop" / "content" / "1158310").lexically_normal());

  put(game / "launcher" / "launcher-settings.json",
      "{\"displayName\": \"Crusader Kings III\", \"version\": \"1.21.0 (Florin)\", \"rawVersion\": \"1.21.0\","
      " \"gameDataPath\": \"~/Documents/Paradox Interactive/Crusader Kings III\","
      " \"exePath\": \"../binaries/ck3.app/Contents/MacOS/ck3\", \"exeArgs\": [\"-gdpr-compliant\"]}");
  Install in;
  std::string data, err;
  REQUIRE(read_launcher_settings(game, in, data, err));
  CHECK(in.game_name == "Crusader Kings III");
  CHECK(in.version == "1.21.0 (Florin)");
  CHECK(in.raw_version == "1.21.0");
  CHECK(in.exe == (game / "binaries" / "ck3.app" / "Contents" / "MacOS" / "ck3").lexically_normal());
  REQUIRE(in.exe_args.size() == 1);
  CHECK(in.exe_args[0] == "-gdpr-compliant");
  CHECK(data == "~/Documents/Paradox Interactive/Crusader Kings III");
  CHECK_FALSE(read_launcher_settings(t.root, in, data, err));
  CHECK_FALSE(err.empty());
}

namespace {
// A game, a Workshop folder and a user folder with the shapes seen in the real ones.
struct World {
  TempDir t;
  Install in;
  World() {
    in.game_dir = t.root / "steamapps" / "common" / "Crusader Kings III";
    in.workshop_dir = workshop_dir_for(in.game_dir);
    in.user_dir = t.root / "Documents" / "Paradox Interactive" / "Crusader Kings III";
    in.raw_version = "1.21.0";
    put(in.game_dir / "game" / "dlc" / "dlc001_preorder" / "dlc001.dlc", "name = \"Garments of the Holy Roman Empire\"\n");
    put(in.game_dir / "game" / "dlc" / "dlc003_fp1" / "dlc003.dlc", "name = \"The Northern Lords\"\npath = \"dlc/x\"\n");
    put(in.game_dir / "game" / "dlc" / "dlc004_ep1" / "dlc004.dlc", "name = \"Royal Court\"\n");
    put(in.game_dir / "game" / "dlc" / "dlc004_ep1" / "readme.txt", "not a dlc");
    // A plain one, one with an author's stale path, one with no descriptor.mod but its own .mod, one with no name.
    put(in.workshop_dir / "100" / "descriptor.mod", "name=\"Zeta Events\"\nsupported_version=\"1.21.*\"\nremote_file_id=\"100\"\n");
    put(in.workshop_dir / "200" / "descriptor.mod",
        "name=\"Alpha Names\"\nsupported_version=\"1.19.*\"\npath=\"C:/Users/Owner/Documents/mod/alpha\"\n");
    put(in.workshop_dir / "300" / "AGOT+.mod", "name=\"\xC3\x89lan Plus\"\nsupported_version=\"1.21.0\"\n");
    put(in.workshop_dir / "400" / "descriptor.mod", "version=\"1\"\n");
    put(in.workshop_dir / "notanid" / "descriptor.mod", "name=\"Ignored\"\n");
    // Local mods: one with a relative path, one whose folder is gone, a stale ugc_ file, one pointing at a Workshop
    // folder (another tool's second descriptor for it).
    fs::create_directories(in.user_dir / "mod" / "local_one");
    put(in.user_dir / "mod" / "local_one.mod", "name=\"Beta Local\"\npath=\"mod/local_one\"\n");
    put(in.user_dir / "mod" / "gone.mod", "name=\"Gone\"\npath=\"mod/gone\"\n");
    put(in.user_dir / "mod" / "ugc_999.mod", "name=\"Stale\"\npath=\"/nowhere\"\n");
    put(in.user_dir / "mod" / "dup.mod", "name=\"Zeta copy\"\npath=\"" + path_to_generic_utf8(in.workshop_dir / "100") + "\"\n");
  }
};
}  // namespace

TEST_CASE("scanning DLC and mods") {
  World w;
  const auto dlcs = scan_dlc(w.in.game_dir);
  REQUIRE(dlcs.size() == 3);
  CHECK(dlcs[0].name == "Garments of the Holy Roman Empire");
  CHECK(dlcs[0].key == "dlc/dlc001_preorder/dlc001.dlc");
  CHECK(dlcs[1].name == "Royal Court");
  CHECK(dlcs[2].key == "dlc/dlc003_fp1/dlc003.dlc");

  const auto mods = scan_mods(w.in.workshop_dir, w.in.user_dir);
  REQUIRE(mods.size() == 4);
  CHECK(mods[0].name == "Alpha Names");
  CHECK(mods[0].key == "mod/ugc_200.mod");
  CHECK(mods[0].workshop);
  CHECK(mods[1].name == "Beta Local");
  CHECK(mods[1].key == "mod/local_one.mod");
  CHECK_FALSE(mods[1].workshop);
  CHECK(mods[2].name == "\xC3\x89lan Plus");  // sorted with its accent folded: between Beta and Zeta
  CHECK(mods[2].source_descriptor.filename() == "AGOT+.mod");
  CHECK(mods[3].name == "Zeta Events");
  CHECK(mods[3].supported_version == "1.21.*");
  CHECK(scan_mods(w.t.root / "none", w.t.root / "none").empty());
}

TEST_CASE("playsets: the file round trip, and the first playset taken from dlc_load.json") {
  Playsets p;
  p.list.push_back({"Default", {{"mod/ugc_1.mod", "One"}, {"mod/x.mod", "X"}}, {"dlc/a/a.dlc"}});
  p.list.push_back({"Second \xC3\xA9", {}, {}});
  p.current = 1;
  Playsets back;
  std::string err;
  REQUIRE(parse_playsets(write_playsets(p), back, err));
  REQUIRE(back.list.size() == 2);
  CHECK(back.current == 1);
  CHECK(back.list[0].mods.size() == 2);
  CHECK(back.list[0].mods[1].key == "mod/x.mod");
  CHECK(back.list[0].mods[1].name == "X");
  CHECK(back.list[0].disabled_dlcs == std::vector<std::string>{"dlc/a/a.dlc"});
  CHECK(back.list[1].name == "Second \xC3\xA9");
  CHECK_FALSE(parse_playsets("{\"playsets\": 3}", back, err));
  CHECK_FALSE(parse_playsets("{\"playsets\": [{\"name\": \"\"}]}", back, err));
  CHECK_FALSE(parse_playsets("not json", back, err));

  World w;
  const auto mods = scan_mods(w.in.workshop_dir, w.in.user_dir);
  const Playset from = playset_from_dlc_load(
      "{\"enabled_mods\": [\"mod/ugc_100.mod\", \"mod/ugc_12345.mod\", \"mod/local_one.mod\", \"mod/ugc_100.mod\"],"
      " \"disabled_dlcs\": [\"dlc/dlc004_ep1/dlc004.dlc\"]}",
      mods, "Default");
  REQUIRE(from.mods.size() == 2);  // the unknown one left out, the repeat once
  CHECK(from.mods[0].key == "mod/ugc_100.mod");
  CHECK(from.mods[0].name == "Zeta Events");
  CHECK(from.mods[1].key == "mod/local_one.mod");
  CHECK(from.disabled_dlcs == std::vector<std::string>{"dlc/dlc004_ep1/dlc004.dlc"});
  CHECK(playset_from_dlc_load("", mods, "D").mods.empty());
  CHECK(playset_from_dlc_load("{broken", mods, "D").mods.empty());

  CHECK(name_taken(p, " default "));
  CHECK(name_taken(p, "DEFAULT"));
  CHECK_FALSE(name_taken(p, "Default", 0));
  CHECK(unused_name(p, [](int n) { return "Playset " + std::to_string(n); }) == "Playset 3");
}

TEST_CASE("the two lists: on to the bottom, off, moved, counted") {
  World w;
  const auto mods = scan_mods(w.in.workshop_dir, w.in.user_dir);
  const auto dlcs = scan_dlc(w.in.game_dir);
  Playset p{"P", {{"mod/ugc_100.mod", "Zeta Events"}, {"mod/ugc_777.mod", "Unsubscribed"}}, {"dlc/dlc004_ep1/dlc004.dlc", "dlc/gone/gone.dlc"}};

  const auto active = active_mods(p, mods);
  REQUIRE(active.size() == 2);
  CHECK(active[0].installed);
  CHECK(active[0].supported_version == "1.21.*");
  CHECK_FALSE(active[1].installed);
  CHECK(active[1].name == "Unsubscribed");
  CHECK(count_active_mods(p, mods) == 1);
  const auto inactive = inactive_mods(p, mods);
  REQUIRE(inactive.size() == 3);
  CHECK(inactive[0].name == "Alpha Names");

  activate_mod(p, inactive[0]);
  activate_mod(p, inactive[0]);  // twice is once
  REQUIRE(p.mods.size() == 3);
  CHECK(p.mods[2].key == "mod/ugc_200.mod");
  CHECK(move_mod(p, 2, 0) == 0);
  CHECK(p.mods[0].key == "mod/ugc_200.mod");
  CHECK(move_mod(p, 0, 99) == 2);
  CHECK(p.mods[2].key == "mod/ugc_200.mod");
  CHECK(move_mod(p, 5, 0) == 5);  // nothing there: unchanged
  deactivate_mod(p, "mod/ugc_777.mod");
  REQUIRE(p.mods.size() == 2);
  CHECK(p.mods[0].key == "mod/ugc_100.mod");

  CHECK(count_active_dlc(p, dlcs) == 2);
  CHECK(inactive_dlc(p, dlcs).size() == 1);
  set_dlc_active(p, "dlc/dlc004_ep1/dlc004.dlc", true);
  CHECK(count_active_dlc(p, dlcs) == 3);
  set_dlc_active(p, "dlc/dlc001_preorder/dlc001.dlc", false);
  set_dlc_active(p, "dlc/dlc001_preorder/dlc001.dlc", false);
  CHECK(inactive_dlc(p, dlcs).size() == 1);
  CHECK(active_dlc(p, dlcs)[0].name == "Royal Court");
}

TEST_CASE("Play: the descriptors and dlc_load.json the game reads") {
  World w;
  const auto mods = scan_mods(w.in.workshop_dir, w.in.user_dir);
  const auto dlcs = scan_dlc(w.in.game_dir);
  // Load order as the player set it: the stale-path Workshop mod, a mod no longer installed, the local one, then
  // the one with only its own .mod file. Two DLC off, one of them no longer installed.
  const Playset p{"P",
                  {{"mod/ugc_200.mod", "Alpha Names"}, {"mod/ugc_777.mod", "Gone"}, {"mod/local_one.mod", "Beta Local"},
                   {"mod/ugc_300.mod", "Elan"}},
                  {"dlc/dlc003_fp1/dlc003.dlc", "dlc/dlc999/x.dlc"}};
  put(w.in.user_dir / "dlc_load.json", "{\"enabled_mods\": [\"mod/ugc_1.mod\"], \"disabled_dlcs\": []}");  // Paradox's
  LaunchPlan plan;
  std::string err;
  REQUIRE(plan_launch(w.in, p, mods, dlcs, plan, err));
  CHECK(plan.enabled_mods == std::vector<std::string>{"mod/ugc_200.mod", "mod/local_one.mod", "mod/ugc_300.mod"});
  CHECK(plan.disabled_dlcs == std::vector<std::string>{"dlc/dlc003_fp1/dlc003.dlc"});
  REQUIRE(apply_launch(w.in, plan, err));

  CHECK(get(w.in.user_dir / "dlc_load.json") ==
        "{\n  \"enabled_mods\": [\n    \"mod/ugc_200.mod\",\n    \"mod/local_one.mod\",\n    \"mod/ugc_300.mod\"\n  ],\n"
        "  \"disabled_dlcs\": [\n    \"dlc/dlc003_fp1/dlc003.dlc\"\n  ]\n}\n");
  CHECK(get(own_dir(w.in) / "dlc_load.before.json") == "{\"enabled_mods\": [\"mod/ugc_1.mod\"], \"disabled_dlcs\": []}");
  const Descriptor alpha = parse_descriptor(get(w.in.user_dir / "mod" / "ugc_200.mod"));
  CHECK(alpha.path == path_to_generic_utf8(w.in.workshop_dir / "200"));
  CHECK(alpha.remote_file_id == "200");
  CHECK(alpha.name == "Alpha Names");
  const Descriptor elan = parse_descriptor(get(w.in.user_dir / "mod" / "ugc_300.mod"));
  CHECK(elan.path == path_to_generic_utf8(w.in.workshop_dir / "300"));
  CHECK(get(w.in.user_dir / "mod" / "local_one.mod") == "name=\"Beta Local\"\npath=\"mod/local_one\"\n");  // untouched
  CHECK_FALSE(fs::exists(w.in.user_dir / "mod" / "ugc_777.mod"));
  CHECK_FALSE(fs::exists(w.in.user_dir / "mod" / "ugc_100.mod"));  // not in the playset: not written

  // The JSON the game reads parses back to the same arrays.
  Json j;
  REQUIRE(parse_json(get(w.in.user_dir / "dlc_load.json"), j, err));
  CHECK(j.get("enabled_mods")->array.size() == 3);

  // A second Play: the backup is the first one still; a file a machine sharing the folder rewrote is put right.
  put(w.in.user_dir / "mod" / "ugc_200.mod", "name=\"Alpha Names\"\npath=\"/the other machine\"\n");
  REQUIRE(apply_launch(w.in, plan, err));
  CHECK(get(own_dir(w.in) / "dlc_load.before.json") == "{\"enabled_mods\": [\"mod/ugc_1.mod\"], \"disabled_dlcs\": []}");
  CHECK(parse_descriptor(get(w.in.user_dir / "mod" / "ugc_200.mod")).path == path_to_generic_utf8(w.in.workshop_dir / "200"));
  for (const auto& e : fs::directory_iterator(w.in.user_dir / "mod"))
    CHECK(e.path().extension() != ".ck3access-tmp");

  // No dlc_load.json before the first Play: the backup says so by being empty.
  World w2;
  LaunchPlan none;
  REQUIRE(plan_launch(w2.in, Playset{"E", {}, {}}, {}, {}, none, err));
  REQUIRE(apply_launch(w2.in, none, err));
  CHECK(get(own_dir(w2.in) / "dlc_load.before.json").empty());
  CHECK(get(w2.in.user_dir / "dlc_load.json") == "{\n  \"enabled_mods\": [],\n  \"disabled_dlcs\": []\n}\n");
}

#include "launcher/session.h"

TEST_CASE("the session: first start, toggling, moving, playsets, Play") {
  World w;
  w.in.game_name = "Crusader Kings III";
  w.in.version = "1.21.0 (Florin)";
  put(w.in.user_dir / "dlc_load.json",
      "{\"enabled_mods\": [\"mod/ugc_100.mod\"], \"disabled_dlcs\": [\"dlc/dlc004_ep1/dlc004.dlc\"]}");
  Session s;
  s.load(w.in);
  CHECK(s.notice.empty());
  REQUIRE(s.playsets().list.size() == 1);
  CHECK(s.playsets().list[0].name == "Default");
  CHECK(s.game_label() == "Crusader Kings III, version 1.21.0 (Florin)");
  CHECK(s.playset_label() == "Playset: Default");
  CHECK(s.dlc_label() == "DLC: 2 of 3 active");
  CHECK(s.mods_label() == "Mods: 1 of 4 active");

  using L = Session::List;
  CHECK(s.labels(L::InactiveMods) ==
        std::vector<std::string>{"Alpha Names, made for version 1.19.*", "Beta Local",
                                  "\xC3\x89lan Plus, made for the current version"});
  // On: to the bottom of the active list; the cursor stays at the same row of the list it is in.
  CHECK(s.toggle(L::InactiveMods, 0) == 0);
  CHECK(s.toggle(L::InactiveMods, 1) == 0);  // the last row taken: the one before it
  CHECK(s.labels(L::ActiveMods) ==
        std::vector<std::string>{"Zeta Events, made for the current version", "Alpha Names, made for version 1.19.*",
                                  "\xC3\x89lan Plus, made for the current version"});
  CHECK(s.toggle(L::InactiveMods, 0) == -1);  // the list is empty now
  CHECK(s.entries(L::InactiveMods).empty());
  CHECK(s.toggle(L::InactiveMods, 0) == -1);
  CHECK(s.move_mod(3, 0) == 0);
  CHECK(s.labels(L::ActiveMods)[0] == "Beta Local");
  CHECK(s.position_label(0, 4) == "1 of 4");
  CHECK(s.toggle(L::ActiveDlc, 1) == 0);
  CHECK(s.dlc_label() == "DLC: 1 of 3 active");
  CHECK(s.toggle(L::InactiveDlc, 0) == 0);

  // Playsets: names checked, a new one is empty and current, deleting moves to a neighbour.
  CHECK(s.create_playset("  ") == "A playset needs a name.");
  CHECK(s.create_playset("default") == "There is already a playset called default.");
  CHECK(s.suggested_name() == "Playset 2");
  CHECK(s.create_playset("Vanilla").empty());
  CHECK(s.playsets().current == 1);
  CHECK(s.mods_label() == "Mods: 0 of 4 active");
  CHECK(s.dlc_label() == "DLC: 3 of 3 active");
  CHECK(s.rename_playset(1, "Default ") == "There is already a playset called Default.");
  CHECK(s.rename_playset(1, "Plain").empty());
  CHECK(s.save().empty());
  CHECK(s.delete_playset(1).empty());
  CHECK(s.playsets().current == 0);
  CHECK(s.delete_playset(0) == "The only playset cannot be deleted.");
  CHECK(s.save().empty());

  // A second start reads the saved file, not dlc_load.json.
  Session again;
  again.load(w.in);
  REQUIRE(again.playsets().list.size() == 1);
  CHECK(again.labels(L::ActiveMods).size() == 4);

  // Play writes what the game reads.
  CHECK(again.prepare_play().empty());
  Json j;
  std::string err;
  REQUIRE(parse_json(get(w.in.user_dir / "dlc_load.json"), j, err));
  REQUIRE(j.get("enabled_mods")->array.size() == 4);
  CHECK(j.get("enabled_mods")->array[0].string == "mod/local_one.mod");
  CHECK(j.get("enabled_mods")->array[3].string == "mod/ugc_300.mod");
  CHECK(fs::exists(w.in.user_dir / "mod" / "ugc_100.mod"));
  CHECK(get(own_dir(w.in) / "dlc_load.before.json").find("ugc_100") != std::string::npos);

  // A playsets file that cannot be read is kept aside and the player told.
  put(playsets_file(w.in), "{ not json");
  Session broken;
  broken.load(w.in);
  CHECK(broken.notice.find("could not be read") != std::string::npos);
  CHECK(fs::exists(own_dir(w.in) / "playsets.unreadable.json"));
  CHECK_FALSE(fs::exists(playsets_file(w.in)));
  REQUIRE(broken.playsets().list.size() == 1);
}

TEST_CASE("discovering the installation") {
  TempDir t;
  Install in;
  CHECK(discover(in, {t.root}, t.root, t.root, {}) == "Crusader Kings III was not found. It must be installed through Steam.");
  const fs::path game = t.root / "steamapps" / "common" / "Crusader Kings III";
  put(t.root / "steamapps" / "appmanifest_1158310.acf", "\"AppState\" { \"installdir\" \"Crusader Kings III\" }");
  fs::create_directories(game);
  CHECK(discover(in, {t.root}, t.root, t.root, {}).find("launcher settings could not be read") != std::string::npos);
  put(game / "launcher" / "launcher-settings.json",
      "{\"displayName\": \"Crusader Kings III\", \"version\": \"1.21.0 (Florin)\", \"rawVersion\": \"1.21.0\","
      " \"gameDataPath\": \"%USER_DOCUMENTS%/Paradox Interactive/Crusader Kings III\","
      " \"exePath\": \"../binaries/ck3.exe\", \"exeArgs\": [\"-gdpr-compliant\"]}");
  CHECK_FALSE(discover(in, {t.root}, t.root, t.root, {}).empty());  // no program file yet
  put(game / "binaries" / "ck3.exe", "");
  CHECK(discover(in, {t.root}, t.root / "home", t.root / "Docs", {}).empty());
  CHECK(in.user_dir == (t.root / "Docs" / "Paradox Interactive" / "Crusader Kings III").lexically_normal());
  CHECK(in.workshop_dir == (t.root / "steamapps" / "workshop" / "content" / "1158310").lexically_normal());
  Overrides o{game, t.root / "u", t.root / "w"};
  CHECK(discover(in, {}, {}, {}, o).empty());
  CHECK(in.user_dir == t.root / "u");
  CHECK(in.workshop_dir == t.root / "w");
}

TEST_CASE("the review's cases: the language inside System, another tool's descriptor, a name pattern, .MOD") {
  // The game's own pdx_settings.txt keeps the language inside "System".
  CHECK(language_from_settings("\"System\"={\n\t\"reset_camera_rotation\"={\n\t\tversion=0\n\t\tenabled=yes\n\t}\n"
                               "\t\"language\"={\n\t\tversion=0\n\t\tvalue=\"l_german\"\n\t}\n}\n\"Graphics\"={ }\n") ==
        "german");

  World w;
  // Another tool's descriptor in mod/ for Workshop mod 100, and dlc_load.json naming that one: still found.
  put(w.in.user_dir / "mod" / "other_tool.MOD",
      "name=\"Zeta via another tool\"\npath=\"" + path_to_generic_utf8(w.in.workshop_dir / "100") + "\"\n");
  put(w.in.user_dir / "mod" / "upper.MOD", "name=\"Upper Case\"\npath=\"mod/local_one\"\n");
  const auto mods = scan_mods(w.in.workshop_dir, w.in.user_dir);
  CHECK(std::any_of(mods.begin(), mods.end(), [](const ModInfo& m) { return m.key == "mod/upper.MOD"; }));
  CHECK(std::none_of(mods.begin(), mods.end(), [](const ModInfo& m) { return m.key == "mod/other_tool.MOD"; }));
  const Playset p = playset_from_dlc_load("{\"enabled_mods\": [\"mod/other_tool.MOD\"]}", mods, "D");
  REQUIRE(p.mods.size() == 1);
  CHECK(p.mods[0].key == "mod/ugc_100.mod");

  // A pattern that lost its number (no locale found) still gives names that differ, and does not loop forever.
  Playsets sets;
  sets.list.push_back({"playsets.numbered_name", {}, {}});
  const std::string n = unused_name(sets, [](int) { return std::string("playsets.numbered_name"); });
  CHECK(n != "playsets.numbered_name");
  CHECK_FALSE(name_taken(sets, n));
}
