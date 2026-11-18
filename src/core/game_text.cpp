#include "core/game_text.h"

namespace ck3::core {
namespace {

struct OpenTag {
  bool link = false;
  std::size_t link_index = 0;  // into GameText::links
  std::size_t text_start = 0;  // where its visible text begins in the output
};

// Collapses runs of spaces and tabs, drops them at the ends of lines, and trims blank lines at both ends.
std::string tidy(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  bool pending_space = false;
  for (char c : s) {
    if (c == '\r') continue;
    if (c == ' ' || c == '\t') { pending_space = true; continue; }
    if (c == '\n') {
      pending_space = false;
      out += '\n';
      continue;
    }
    if (pending_space && !out.empty() && out.back() != '\n') out += ' ';
    pending_space = false;
    out += c;
  }
  const auto first = out.find_first_not_of('\n');
  if (first == std::string::npos) return {};
  const auto last = out.find_last_not_of('\n');
  return out.substr(first, last - first + 1);
}

}  // namespace

GameText clean_game_text(std::string_view raw, const std::function<std::string(std::string_view)>& icon_word) {
  GameText result;
  std::string out;
  std::vector<OpenTag> open;
  auto close_tag = [&] {
    if (open.empty()) return;
    const OpenTag tag = open.back();
    open.pop_back();
    if (tag.link) result.links[tag.link_index].label = tidy(std::string_view(out).substr(tag.text_start));
  };

  std::size_t i = 0;
  while (i < raw.size()) {
    const char c = raw[i];
    if (c == kTagByte) {
      if (i + 1 < raw.size() && raw[i + 1] == '!') {
        close_tag();
        i += 2;
        continue;
      }
      // The tag runs to the next space, which belongs to the tag. A tag cut off by the end of the text, or by a
      // line break, is dropped whole.
      std::size_t end = i + 1;
      while (end < raw.size() && raw[end] != ' ' && raw[end] != '\n' && raw[end] != kTagByte && raw[end] != kIconByte) end++;
      const std::string_view tag = raw.substr(i + 1, end - i - 1);
      OpenTag entry;
      entry.text_start = out.size();
      static constexpr std::string_view kTooltip = "TOOLTIP:";
      if (tag.substr(0, kTooltip.size()) == kTooltip) {
        const std::string_view args = tag.substr(kTooltip.size());
        const std::size_t comma = args.find(',');
        TextLink link;
        link.kind = std::string(args.substr(0, comma));
        if (comma != std::string_view::npos) link.key = std::string(args.substr(comma + 1));
        entry.link = true;
        entry.link_index = result.links.size();
        result.links.push_back(std::move(link));
      }
      open.push_back(entry);
      i = end < raw.size() && raw[end] == ' ' ? end + 1 : end;
      continue;
    }
    if (c == kIconByte) {
      const std::size_t end = raw.find('!', i + 1);
      if (end == std::string_view::npos) { i++; continue; }  // no closing mark: drop the byte, keep the text
      const std::string_view name = raw.substr(i + 1, end - i - 1);
      result.icons.emplace_back(name);
      if (icon_word) {
        const std::string word = icon_word(name);
        if (!word.empty()) { out += ' '; out += word; out += ' '; }
      }
      i = end + 1;
      continue;
    }
    out += c;
    i++;
  }
  while (!open.empty()) close_tag();  // a tag left open runs to the end of the text
  result.text = tidy(out);
  return result;
}

std::string plain_game_text(std::string_view raw) { return clean_game_text(raw).text; }

}  // namespace ck3::core
