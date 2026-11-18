#pragma once
// The game's formatted text, made speakable. A text widget holds the game's formatted source, not plain text
// (CLAUDE.md "Game facts"): byte 0x15 opens a tag that runs to the next space (`high`, `bold`, `V;`,
// `TOOLTIP:GAME_CONCEPT,culture`), 0x15 followed by `!` closes the innermost open tag, and byte 0x16 opens an icon
// name closed by `!`. Engine-free: bytes in, text and structure out.
//
// STATUS 2026-11-18: written from the format as recorded in the first live session, not yet checked against a
// wide sample of real strings. Unknown shapes pass through as text rather than being guessed at.
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace ck3::core {

inline constexpr char kTagByte = '\x15';
inline constexpr char kIconByte = '\x16';

// A stretch of text that carries its own tooltip: `TOOLTIP:<kind>,<key>` around the visible words.
struct TextLink {
  std::string kind;   // "GAME_CONCEPT", ...
  std::string key;    // "culture"; everything after the first comma, so further arguments stay attached
  std::string label;  // the visible words inside the tag, cleaned
};

struct GameText {
  std::string text;                // tags removed, icons replaced or removed, spaces tidied; line breaks kept
  std::vector<TextLink> links;     // in order of appearance
  std::vector<std::string> icons;  // every icon name met, in order (for finding the ones that need a word)
};

// `icon_word`, if set, gives the spoken word for an icon name (empty = say nothing). Never the icon's own name:
// a sprite name is not speech.
GameText clean_game_text(std::string_view raw, const std::function<std::string(std::string_view icon)>& icon_word = {});
// The text alone.
std::string plain_game_text(std::string_view raw);

}  // namespace ck3::core
