#include <ostream>   // MSVC: doctest prints a string_view through it

#include <doctest/doctest.h>
#include "core/game_text.h"

using namespace ck3::core;

TEST_CASE("plain text passes through; spaces are tidied and line breaks kept") {
  CHECK(plain_game_text("Exit to Desktop") == "Exit to Desktop");
  CHECK(plain_game_text("  two   spaces \n\n next  line \n") == "two spaces\nnext line");
  CHECK(plain_game_text("") == "");
}

TEST_CASE("format tags vanish with their closing marks, nested or not") {
  CHECK(plain_game_text("\x15high Continue\x15!") == "Continue");
  CHECK(plain_game_text("Start \x15" "bold a \x15high new\x15! game\x15! now") == "Start a new game now");
  CHECK(plain_game_text("\x15V; 12\x15! of \x15" "E; 20\x15!") == "12 of 20");
  CHECK(plain_game_text("left open \x15high to the end") == "left open to the end");
  CHECK(plain_game_text("stray close\x15! mark") == "stray close mark");
}

TEST_CASE("a tooltip tag becomes a link carrying its kind, key and visible words") {
  GameText t = clean_game_text("Your \x15TOOLTIP:GAME_CONCEPT,culture \x15high Culture\x15!\x15! shapes your \x15TOOLTIP:GAME_CONCEPT,innovation,extra innovations\x15!.");
  CHECK(t.text == "Your Culture shapes your innovations.");
  REQUIRE(t.links.size() == 2);
  CHECK(t.links[0].kind == "GAME_CONCEPT");
  CHECK(t.links[0].key == "culture");
  CHECK(t.links[0].label == "Culture");
  CHECK(t.links[1].key == "innovation,extra");
  CHECK(t.links[1].label == "innovations");
}

TEST_CASE("an icon is never spoken by its sprite name: it is dropped, or replaced by a word the caller supplies") {
  GameText t = clean_game_text("Cost: \x16gold_icon! 50");
  CHECK(t.text == "Cost: 50");
  CHECK(t.icons == std::vector<std::string>{"gold_icon"});
  GameText w = clean_game_text("Cost:\x16gold_icon!50 \x16unknown!", [](std::string_view icon) {
    return icon == "gold_icon" ? std::string("gold") : std::string();
  });
  CHECK(w.text == "Cost: gold 50");
  CHECK(plain_game_text("broken \x16icon without an end") == "broken icon without an end");
}

TEST_CASE("an icon-only concept's icon is said as the concept's name") {
  // Read from the running game 2026-12-20 (an interaction's effects, 1.21.2), byte for byte.
  const std::string raw = "\xE2\x80\xA2 Gains \x15TOOLTIP:GAME_CONCEPT,dread_i \x16" "dread_icon!\x15!\x15V; 10\x15!\x15!"
                          " \x16warning_icon! \x15TOOLTIP:GAME_CONCEPT,tyranny Tyranny\x15!";
  CHECK(plain_game_text(raw) == "\xE2\x80\xA2 Gains 10 Tyranny");
  set_concept_name([](std::string_view key) { return key == "dread_i" ? std::string("Dread") : std::string(); });
  const GameText t = clean_game_text(raw);
  set_concept_name({});
  CHECK(t.text == "\xE2\x80\xA2 Gains Dread 10 Tyranny");
  REQUIRE(t.links.size() == 2);
  CHECK(t.links[0].label == "Dread");
  // The game often writes the name after the icon itself: said once.
  set_concept_name([](std::string_view key) { return key == "hook_i" ? std::string("Hook") : std::string(); });
  const GameText h = clean_game_text("Use a \x15TOOLTIP:GAME_CONCEPT,hook_i \x16" "cs_weak_hook_icon!\x15!\x15" "e; "
                                     "\x15TOOLTIP:GAME_CONCEPT,hook Hook\x15!\x15!");
  set_concept_name({});
  CHECK(h.text == "Use a Hook");
  // An icon in no concept: the word the mod gives it.
  set_icon_name([](std::string_view icon) { return icon == "trigger_pass" ? std::string("Met:") : std::string(); });
  const GameText m = clean_game_text("\x16trigger_pass! You are an adult \x16unknown! here");
  set_icon_name({});
  CHECK(m.text == "Met: You are an adult here");
  // An icon before an amount: what the amount is of; before a word, nothing (the word says it).
  set_amount_icon_name([](std::string_view icon) { return icon == "prestige_icon" ? std::string("Prestige") : std::string(); });
  const GameText cost = clean_game_text("\x16prestige_icon!100");
  const GameText tagged = clean_game_text("\x16prestige_icon! \x15V; \xE2\x88\x92" "5\x15!");
  const GameText worded = clean_game_text("\x16prestige_icon! Taxes");
  set_amount_icon_name({});
  CHECK(cost.text == "Prestige 100");
  CHECK(tagged.text == "Prestige \xE2\x88\x92" "5");
  CHECK(worded.text == "Taxes");
  // An icon that is the whole of a link of another kind: what the link is of; one with words beside it in the link
  // says nothing more (the words name it).
  set_link_name([](std::string_view kind, std::string_view key) {
    return kind == "VASSAL_STANCE" && key == "courtly" ? std::string("Courtly")
           : kind == "GOVERNMENT_TYPE"                 ? std::string("Feudal Government")
                                                       : std::string();
  });
  const GameText s = clean_game_text("\x15TOOLTIP:VASSAL_STANCE,courtly \x15L; \x16" "courtly_icon!\x15!\x15!, and more");
  const GameText twice = clean_game_text("\x15TOOLTIP:VASSAL_STANCE,courtly \x15L; \x16" "courtly_icon!\x15!\x15! Courtly Vassal Opinion");
  const GameText g = clean_game_text("\x15TOOLTIP:GOVERNMENT_TYPE,feudal_government \x15L; \x16government_type_feudal! Feudal\x15!\x15!");
  set_link_name({});
  CHECK(s.text == "Courtly, and more");
  CHECK(twice.text == "Courtly Vassal Opinion");
  set_link_name([](std::string_view, std::string_view key) {
    return key == "court_physician_court_position" ? std::string("Personal Physician") : std::string();
  });
  const GameText after = clean_game_text("Your \x15TOOLTIP:COURT_POSITION_TYPE,court_physician_court_position \x15L; "
                                         "Personal Physician\x15!\x15! \x15TOOLTIP:COURT_POSITION_TYPE,"
                                         "court_physician_court_position \x16" "court_icon!\x15!");
  set_link_name({});
  CHECK(after.text == "Your Personal Physician");
  set_concept_name([](std::string_view key) { return key == "gold_i" ? std::string("Gold") : std::string(); });
  const GameText gold = clean_game_text("in exchange for \x15TOOLTIP:GAME_CONCEPT,gold Gold\x15! "
                                        "\x15TOOLTIP:GAME_CONCEPT,gold_i \x16gold_icon!\x15!. The greedier");
  set_concept_name({});
  CHECK(gold.text == "in exchange for Gold. The greedier");
  CHECK(g.text == "Feudal");
}

// Every string below was read from the running game on 2026-11-18 (main menu, 1.21.0), byte for byte.
TEST_CASE("real main menu texts") {
  CHECK(plain_game_text("Game Version: Florin (1.21.0)\nMP Checksum: \x15V; 8d18\x15!  ") == "Game Version: Florin (1.21.0)\nMP Checksum: 8d18");
  CHECK(plain_game_text("\x15high;bold Character of the Week\x15!") == "Character of the Week");
  CHECK(plain_game_text("\x15high;bold Duke Krutoj\x15!, \x15medium 31\x15!") == "Duke Krutoj, 31");
  CHECK(plain_game_text("Difficulty: \x15" "difficulty_medium Medium\x15!") == "Difficulty: Medium");

  GameText culture = clean_game_text("\x15" "E; \x15TOOLTIP:GAME_CONCEPT,culture Culture\x15!\x15!: \x15high Polabian\x15!");
  CHECK(culture.text == "Culture: Polabian");
  REQUIRE(culture.links.size() == 1);
  CHECK(culture.links[0].kind == "GAME_CONCEPT");
  CHECK(culture.links[0].key == "culture");
  CHECK(culture.links[0].label == "Culture");

  GameText government = clean_game_text("\x15high \x15TOOLTIP:GOVERNMENT_TYPE,feudal_government \x15L; \x16government_type_feudal! Feudal\x15!\x15!\x15!");
  CHECK(government.text == "Feudal");
  REQUIRE(government.links.size() == 1);
  CHECK(government.links[0].kind == "GOVERNMENT_TYPE");
  CHECK(government.links[0].key == "feudal_government");
  CHECK(government.links[0].label == "Feudal");
  CHECK(government.icons == std::vector<std::string>{"government_type_feudal"});
}

TEST_CASE("real tooltips: lines, a heading whose tag closes on the next line, nested styles") {
  GameText save = clean_game_text("\x15T Continue From Save Game\n\x15!\"duchess_matilda_of_tuscany_1071_03_25\"\n\x15V; Duchess Matilda\x15!\n\x15V; Duchy of Tuscany\x15!\n\x15V; 25 March, 1071\x15!\nCloud Save");
  REQUIRE(save.lines.size() == 6);
  CHECK(save.lines[0].text == "Continue From Save Game");
  CHECK(save.lines[0].heading_level == 1);
  CHECK(save.lines[1].text == "\"duchess_matilda_of_tuscany_1071_03_25\"");
  CHECK(save.lines[1].heading_level == 0);
  CHECK(save.lines[2].text == "Duchess Matilda");
  CHECK(save.lines[5].text == "Cloud Save");

  GameText youtube = clean_game_text("\x15T Subscribe to our YouTube channel!\x15!\nLearn more about CKIII, the people behind the game, and the history that inspires us.\n\n\x15P \x15I Click to open webpage\x15!\x15!");
  REQUIRE(youtube.lines.size() == 3);
  CHECK(youtube.lines[0].text == "Subscribe to our YouTube channel!");
  CHECK(youtube.lines[0].heading_level == 1);
  CHECK(youtube.lines[1].heading_level == 0);
  CHECK(youtube.lines[2].text == "Click to open webpage");
  CHECK(youtube.text == "Subscribe to our YouTube channel!\nLearn more about CKIII, the people behind the game, and the history that inspires us.\nClick to open webpage");
}

TEST_CASE("a line is a heading only when all of it is; subheadings rank below headings") {
  GameText t = clean_game_text("\x15T Title\x15! and more\n\x15S Sub\x15!\n\x15TS Small\x15!");
  REQUIRE(t.lines.size() == 3);
  CHECK(t.lines[0].heading_level == 0);
  CHECK(t.lines[1].heading_level == 3);
  CHECK(t.lines[2].heading_level == 2);
}

// Read from the running game on 2026-11-18, in a started game (the lifestyle button's tooltip). The probe that
// captured it flattens line breaks to spaces, so the two breaks here are placed where the spaces doubled.
TEST_CASE("a real in-game tooltip: a heading holding a link, a warning with an icon, an instruction") {
  GameText t = clean_game_text(
      "\x15T \x15" "E; \x15TOOLTIP:GAME_CONCEPT,lifestyle Lifestyle\x15!\x15!: None\x15!\n\x16warning_icon! \x15X You have not selected a "
      "\x15" "E; \x15TOOLTIP:GAME_CONCEPT,lifestyle Lifestyle\x15!\x15!\x15!\n\n\x15I Click to view \x15" "E; \x15TOOLTIP:GAME_CONCEPT,lifestyle Lifestyle\x15!\x15!\x15!");
  REQUIRE(t.lines.size() == 3);
  CHECK(t.lines[0].text == "Lifestyle: None");
  CHECK(t.lines[0].heading_level == 1);
  CHECK(t.lines[1].text == "You have not selected a Lifestyle");
  CHECK(t.lines[2].text == "Click to view Lifestyle");
  REQUIRE(t.links.size() == 3);
  for (const TextLink& link : t.links) {
    CHECK(link.kind == "GAME_CONCEPT");
    CHECK(link.key == "lifestyle");
    CHECK(link.label == "Lifestyle");
  }
  CHECK(t.lines[0].links.size() == 1);
  CHECK(t.icons == std::vector<std::string>{"warning_icon"});
}

TEST_CASE("a real concept tooltip from a followed link: a list indented with no-break spaces, a link of another kind") {
  GameText t = clean_game_text(
      "Government sub-type:\n\xC2\xA0\xC2\xA0\xC2\xA0\xC2\xA0\xE2\x80\xA2\xC2\xA0\x15TOOLTIP:GOVERNMENT_TYPE,japan_feudal_government "
      "\x15L; \x16government_type_soryo! S\xC5\x8Dry\xC5\x8D\x15!\x15!\n\n\n\x15" "F Feudalism was the dominant government form\x15!");
  REQUIRE(t.lines.size() == 3);
  CHECK(t.lines[0].text == "Government sub-type:");
  CHECK(t.lines[1].text == "\xE2\x80\xA2 S\xC5\x8Dry\xC5\x8D");   // the bullet stays, the indent goes
  REQUIRE(t.lines[1].links.size() == 1);
  CHECK(t.lines[1].links[0].kind == "GOVERNMENT_TYPE");
  CHECK(t.lines[1].links[0].key == "japan_feudal_government");
  CHECK(t.lines[1].links[0].label == "S\xC5\x8Dry\xC5\x8D");
  CHECK(t.lines[2].text == "Feudalism was the dominant government form");
}

TEST_CASE("the credits: a product, a department and a role are headings of three levels, names are plain lines") {
  GameText t = clean_game_text(
      "\x15" "credits_title SOME GAME\x15!\n\n\x15" "credits_header DESIGN\x15!\n\x15" "credits_subheader Game Design\x15!\n"
      "First Person\nSecond Person\n\n\n");
  REQUIRE(t.lines.size() == 5);
  CHECK(t.lines[0].text == "SOME GAME");
  CHECK(t.lines[0].heading_level == 1);
  CHECK(t.lines[1].text == "DESIGN");
  CHECK(t.lines[1].heading_level == 2);
  CHECK(t.lines[2].text == "Game Design");
  CHECK(t.lines[2].heading_level == 3);
  CHECK(t.lines[3].text == "First Person");
  CHECK(t.lines[3].heading_level == 0);
  CHECK(t.lines[4].text == "Second Person");
}

TEST_CASE("the format's own tooltip: tag is a link to a localization key (a merged message's 'N others')") {
  // as seen live 2026-11-20 in a merged feed message
  GameText t = clean_game_text("\x15V You\x15!, \x15V You\x15! and \x15tooltip:message_consolidation_names \x15L \x15V; 2\x15! others \x15!\x15! gained it");
  CHECK(t.text == "You, You and 2 others gained it");
  REQUIRE(t.links.size() == 1);
  CHECK(t.links[0].kind == kFormatTooltip);
  CHECK(t.links[0].key == "message_consolidation_names");
  CHECK(t.links[0].label == "2 others");
}


TEST_CASE("a click's target is kept with its words, apart from the tooltips") {
  // A memory, as the memories window shows it (2026-11-20).
  const std::string raw = "I fell in love with \x15ONCLICK:CHARACTER,32650 \x15TOOLTIP:CHARACTER,32650 \x15L Bébinn Briain\x15!\x15!\x15!.";
  const GameText t = clean_game_text(raw);
  CHECK(t.text == "I fell in love with Bébinn Briain.");
  REQUIRE(t.clicks.size() == 1);
  CHECK(t.clicks[0].kind == "CHARACTER");
  CHECK(t.clicks[0].key == "32650");
  CHECK(t.clicks[0].label == "Bébinn Briain");
  REQUIRE(t.links.size() == 1);   // the tooltip, once
  CHECK(t.links[0].kind == "CHARACTER");
}

TEST_CASE("each line keeps the tags opened on it") {
  const GameText t = clean_game_text("Tazone da Baggio\n\x15" "ck3access_personality Balanced\x15!");
  REQUIRE(t.lines.size() == 2);
  CHECK(t.lines[0].tags.empty());
  REQUIRE(t.lines[1].tags.size() == 1);
  CHECK(t.lines[1].tags[0] == "ck3access_personality");
  CHECK(t.lines[1].text == "Balanced");
}

TEST_CASE("numbers and opinions as the game prints them") {
  CHECK(is_number("12"));
  CHECK(is_number("-3.5"));
  CHECK(is_number("+4"));
  CHECK(is_number("\xE2\x88\x92" "12"));
  CHECK_FALSE(is_number(""));
  CHECK_FALSE(is_number("-"));
  CHECK_FALSE(is_number("12a"));
  CHECK(is_number("3.91K"));
  CHECK(is_number("+1.2M"));
  CHECK(is_number("-5%"));
  CHECK_FALSE(is_number("%"));
  CHECK_FALSE(is_number("K"));
  CHECK_FALSE(is_number("12k"));
  CHECK(is_fraction("20/38.8"));
  CHECK(is_fraction("0 / 4"));
  CHECK(is_fraction("1/20"));
  CHECK_FALSE(is_fraction("20"));
  CHECK_FALSE(is_fraction("/4"));
  CHECK_FALSE(is_fraction("0/4 Trade Posts"));
  CHECK(is_opinion("+100"));
  CHECK(is_opinion("-8"));
  CHECK(is_opinion("\xE2\x88\x92" "8"));
  CHECK(is_opinion("0"));
  CHECK_FALSE(is_opinion("12"));
  CHECK_FALSE(is_opinion("+1.5"));
  CHECK_FALSE(is_opinion("+"));
  CHECK_FALSE(is_opinion("Friend"));
  CHECK(has_number("Besieging Army: 627", "627"));
  CHECK(has_number("Total Soldiers: 683/683", "683"));
  CHECK(has_number("Garrison: 184", "184"));
  CHECK_FALSE(has_number("Besieging Army: 627", "62"));
  CHECK_FALSE(has_number("Monthly: 1.27", "27"));
  CHECK_FALSE(has_number("1,627 soldiers", "627"));
  CHECK_FALSE(has_number("anything", ""));
}
