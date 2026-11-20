#include "core/text_entry.h"

#include <vector>

#include "core/loc.h"

namespace ck3::core::text_entry {
namespace {

// The byte offsets at which each character of a UTF-8 text starts, plus the end.
std::vector<std::size_t> starts(std::string_view s) {
  std::vector<std::size_t> out;
  for (std::size_t i = 0; i < s.size(); i++)
    if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) out.push_back(i);
  out.push_back(s.size());
  return out;
}

std::string spoken(std::string_view run) { return run == " " ? loc::text("edit.space") : std::string(run); }

}  // namespace

std::string change(std::string_view before, std::string_view after) {
  if (before == after) return {};
  const std::vector<std::size_t> a = starts(before), b = starts(after);
  const std::size_t na = a.size() - 1, nb = b.size() - 1;   // characters in each
  std::size_t prefix = 0;
  while (prefix < na && prefix < nb &&
         before.substr(a[prefix], a[prefix + 1] - a[prefix]) == after.substr(b[prefix], b[prefix + 1] - b[prefix]))
    prefix++;
  std::size_t suffix = 0;
  while (suffix < na - prefix && suffix < nb - prefix &&
         before.substr(a[na - suffix - 1], a[na - suffix] - a[na - suffix - 1]) ==
             after.substr(b[nb - suffix - 1], b[nb - suffix] - b[nb - suffix - 1]))
    suffix++;
  const std::string_view added = after.substr(b[prefix], b[nb - suffix] - b[prefix]);
  const std::string_view removed = before.substr(a[prefix], a[na - suffix] - a[prefix]);
  // One character typed (over a selection or not) is the screen reader's to echo, as it echoes every key; more at
  // once came from the clipboard or an input method, which the reader does not hear.
  if (!added.empty()) return nb - suffix - prefix == 1 ? std::string() : spoken(added);
  return spoken(removed);
}

std::string at_caret(std::string_view text, int caret) {
  const std::vector<std::size_t> s = starts(text);
  const std::size_t count = s.size() - 1;
  if (caret < 0 || static_cast<std::size_t>(caret) >= count) return loc::text("value.blank");
  const std::size_t i = static_cast<std::size_t>(caret);
  return spoken(text.substr(s[i], s[i + 1] - s[i]));
}

}  // namespace ck3::core::text_entry
