#include <doctest/doctest.h>
#include "core/game_text.h"

using namespace ck3::core;

TEST_CASE("plain text passes through; spaces are tidied and line breaks kept") {
  CHECK(plain_game_text("Exit to Desktop") == "Exit to Desktop");
  CHECK(plain_game_text("  two   spaces \n\n next  line \n") == "two spaces\n\nnext line");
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
