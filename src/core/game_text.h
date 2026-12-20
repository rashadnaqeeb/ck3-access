#pragma once
// The game's formatted text, made speakable. A text widget holds the game's formatted source, not plain text
// (docs/game-facts.md): byte 0x15 opens a tag that runs to the next space (`high`, `bold`, `V;`,
// `TOOLTIP:GAME_CONCEPT,culture`), 0x15 followed by `!` closes the innermost open tag, and byte 0x16 opens an icon
// name closed by `!`. Engine-free: bytes in, text and structure out.
//
// Checked 2026-11-18 against every marked-up string on the live main menu and its tooltips (tests/game_text_tests.cpp
// holds them): tags are `;`-separated style names (`high;bold`, `V;`), they nest, a tag may close on a later line
// than it opened, and tooltips are several lines separated by line breaks. The style names are defined in the
// game's gui/preload/textformatting.gui; the only ones with meaning beyond looks are the tooltip headings.
// Not yet seen: text from inside a running game (character windows, events). Unknown shapes pass through as text.
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace ck3::core {

inline constexpr char kTagByte = '\x15';
inline constexpr char kIconByte = '\x16';

// A stretch of text that carries its own tooltip: `TOOLTIP:<kind>,<key>` around the visible words, or the text
// format's own `tooltip:<key>` (a localization key the game shows for the words; only the text it is in can answer
// it, for the words' position: kind kFormatTooltip, key the localization key).
inline constexpr std::string_view kFormatTooltip = "tooltip";
struct TextLink {
  std::string kind;   // "GAME_CONCEPT", ...; kFormatTooltip for a `tooltip:` format
  std::string key;    // "culture"; everything after the first comma, so further arguments stay attached
  std::string label;  // the visible words inside the tag, cleaned
};

// One line of a text, as a tooltip document wants it.
struct TextLine {
  std::string text;
  int heading_level = 0;        // 1 `T` / tooltip_heading, 2 `TS` / tooltip_heading_small, 3 `S` / tooltip_subheading;
                                // (the credits' `credits_title`, `credits_header`, `credits_subheader` likewise);
                                // set when everything on the line is inside such a tag
  std::vector<TextLink> links;  // the links that START on this line
  std::vector<std::string> tags;  // every tag opened on this line, as written (`high;bold`, `TOOLTIP:...`)
};

struct GameText {
  std::string text;                // tags removed, icons replaced or removed, spaces tidied; non-empty lines joined
                                   // by a line break
  std::vector<TextLink> links;     // in order of appearance
  std::vector<std::string> icons;  // every icon name met, in order (for finding the ones that need a word)
  std::vector<TextLine> lines;     // the same text line by line, empty lines dropped
  // What a click on words does (`ONCLICK:CHARACTER,32650` around a name: the game opens that character), in order
  // of appearance: kind "CHARACTER", key "32650", label the words. Not tooltips: `links` has those.
  std::vector<TextLink> clicks;
};

// `icon_word`, if set, gives the spoken word for an icon name (empty = say nothing). Never the icon's own name:
// a sprite name is not speech.
// An icon the game wraps in a concept's tooltip whose key ends in `_i` (`TOOLTIP:GAME_CONCEPT,dread_i` around
// `dread_icon`: the game's icon-only concepts) is said as the concept's name, which `set_concept_name` supplies (the
// game layer, from the game's localization; unset, as in the tests, such an icon says nothing). `icon_word` wins.
GameText clean_game_text(std::string_view raw, const std::function<std::string(std::string_view icon)>& icon_word = {});
// Set once at start: the name of the concept with this key ("dread_i"), or empty.
void set_concept_name(std::function<std::string(std::string_view concept_key)> name_of);
// Set once at start: the word for an icon that is in no concept (`trigger_pass`, a requirement met), or empty.
void set_icon_name(std::function<std::string(std::string_view icon)> name_of);
// Set once at start: the word for an icon said only when an amount follows it (`prestige_icon` before "100": the
// only word for what is paid; before a word, "gold_icon Taxes", the word says it), or empty.
void set_amount_icon_name(std::function<std::string(std::string_view icon)> name_of);
// Set once at start: the name of what a link of this kind and key is of (`VASSAL_STANCE`, `courtly`: "Courtly"), or
// empty; said for an icon that is the whole of such a link (no words of its own in it).
void set_link_name(std::function<std::string(std::string_view kind, std::string_view key)> name_of);
// The text alone.
std::string plain_game_text(std::string_view raw);

// A number as the game prints one on its own: digits, a decimal point allowed, after an optional sign ("+", "-", or
// U+2212, the minus sign the game writes), and a K or M after it for thousands or millions, or a per cent sign.
// "12", "-3.5", "\u221212", "3.91K", "0%".
bool is_number(std::string_view s);
// Two numbers the game prints as a share of a whole: "20/38.8", "0 / 4", "1/20" (spaces around the slash allowed).
bool is_fraction(std::string_view s);
// An opinion as the game prints it beside a portrait or as a tooltip's first line: a signed whole number, or "0"
// (an opinion of nothing has no sign). "+100", "-8", "\u22128", "0"; not "12" or "+1.5".
bool is_opinion(std::string_view s);
// Whether `number` stands in `line` as a number of its own, not as part of a longer one: "627" in "Besieging Army:
// 627" and "683" in "Total Soldiers: 683/683", not "62" in "627" nor "27" in "1.27".
bool has_number(std::string_view line, std::string_view number);

}  // namespace ck3::core
