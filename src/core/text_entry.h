#pragma once
// What to say while a text field is being typed into: the echo of each change and of each move of the caret.
// After wotr-access's TextEntry.Echo (src/UI/TextEntry.cs), which diffs the field's text by common prefix so an
// edit in the middle reads the right character; the caret reading is new here (wotr-access left the caret silent).
// Text is UTF-8; positions are in characters (code points), as the game's text fields count them.
#include <string>
#include <string_view>

namespace ck3::core::text_entry {

// The field went from `before` to `after`: what was taken out (the character deleted, alone), or what came in at
// once (a paste); a lone space is named. Empty when nothing changed and when one character was typed: the screen
// reader echoes typed keys itself (the user, 2026-11-20).
std::string change(std::string_view before, std::string_view after);

// The caret moved to `caret` without the text changing: the character it now stands before, a space named, or
// "blank" at the end of the text.
std::string at_caret(std::string_view text, int caret);

}  // namespace ck3::core::text_entry
