#include "core/game_text.h"

#include <algorithm>

namespace ck3::core {
namespace {

struct OpenTag {
  int heading = 0;  // 0 = not a heading style
  bool link = false;
  std::size_t line = 0, link_index = 0;  // where its TextLink lives
  bool click = false;
  std::size_t click_index = 0;           // where its click lives (GameText::clicks)
};

// Collapses runs of spaces and tabs and trims both ends. A no-break space (U+00A0) counts as a space: the game
// indents list lines with runs of them.
std::string tidy(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  bool pending_space = false;
  for (std::size_t i = 0; i < s.size(); i++) {
    const char c = s[i];
    if (c == '\xC2' && i + 1 < s.size() && s[i + 1] == '\xA0') { pending_space = true; i++; continue; }
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { pending_space = true; continue; }
    if (pending_space && !out.empty()) out += ' ';
    pending_space = false;
    out += c;
  }
  return out;
}

int heading_of(std::string_view tag) {
  int level = 0;
  std::size_t start = 0;
  while (start <= tag.size()) {
    std::size_t end = tag.find(';', start);
    if (end == std::string_view::npos) end = tag.size();
    const std::string_view name = tag.substr(start, end - start);
    int l = 0;
    if (name == "T" || name == "tooltip_heading") l = 1;
    else if (name == "TS" || name == "tooltip_heading_small") l = 2;
    else if (name == "S" || name == "tooltip_subheading") l = 3;
    // The credits' three sizes of heading (gui/preload/textformatting.gui): the product, a department, a role.
    else if (name == "credits_title") l = 1;
    else if (name == "credits_header") l = 2;
    else if (name == "credits_subheader") l = 3;
    if (l != 0 && (level == 0 || l < level)) level = l;
    start = end + 1;
  }
  return level;
}

std::function<std::string(std::string_view)>& concept_name() {
  static std::function<std::string(std::string_view)> name_of;
  return name_of;
}
std::function<std::string(std::string_view, std::string_view)>& link_name() {
  static std::function<std::string(std::string_view, std::string_view)> name_of;
  return name_of;
}
std::function<std::string(std::string_view)>& icon_name() {
  static std::function<std::string(std::string_view)> name_of;
  return name_of;
}
std::function<std::string(std::string_view)>& amount_icon_name() {
  static std::function<std::string(std::string_view)> name_of;
  return name_of;
}

}  // namespace

void set_concept_name(std::function<std::string(std::string_view)> name_of) { concept_name() = std::move(name_of); }
void set_icon_name(std::function<std::string(std::string_view)> name_of) { icon_name() = std::move(name_of); }
void set_amount_icon_name(std::function<std::string(std::string_view)> name_of) {
  amount_icon_name() = std::move(name_of);
}
void set_link_name(std::function<std::string(std::string_view, std::string_view)> name_of) {
  link_name() = std::move(name_of);
}

GameText clean_game_text(std::string_view raw, const std::function<std::string(std::string_view)>& icon_word) {
  GameText result;
  // Lines are built raw (untidied) and tidied at the end; a link's label is collected the same way.
  struct Line {
    std::string text;
    std::vector<TextLink> links;
    std::vector<std::string> tags;
    bool any_plain = false;   // a visible character outside every heading tag
    int heading = 0;          // the strongest heading style a visible character sat in
    // Where a concept's name stands for its icon (offset into text, the name), to drop it when the game writes the
    // name itself after the icon ("Use a [hook icon] Hook").
    std::vector<std::pair<std::size_t, std::string>> icon_names;
  };
  std::vector<Line> lines(1);
  std::vector<OpenTag> open;

  auto heading_now = [&] {
    int level = 0;
    for (const OpenTag& t : open)
      if (t.heading != 0 && (level == 0 || t.heading < level)) level = t.heading;
    return level;
  };
  auto put = [&](char c) {
    Line& line = lines.back();
    line.text += c;
    for (const OpenTag& t : open) {
      if (t.link) lines[t.line].links[t.link_index].label += c;
      if (t.click) result.clicks[t.click_index].label += c;
    }
    if (c == ' ' || c == '\t' || c == '\r') return;
    const int level = heading_now();
    if (level == 0) line.any_plain = true;
    else if (line.heading == 0 || level < line.heading) line.heading = level;
  };

  std::size_t i = 0;
  while (i < raw.size()) {
    const char c = raw[i];
    if (c == kTagByte) {
      if (i + 1 < raw.size() && raw[i + 1] == '!') {
        if (!open.empty()) open.pop_back();
        i += 2;
        continue;
      }
      // The tag runs to the next space, which belongs to the tag. One cut off by a line break or by the end of the
      // text still counts as opened.
      std::size_t end = i + 1;
      while (end < raw.size() && raw[end] != ' ' && raw[end] != '\n' && raw[end] != kTagByte && raw[end] != kIconByte) end++;
      const std::string_view tag = raw.substr(i + 1, end - i - 1);
      lines.back().tags.emplace_back(tag);
      OpenTag entry;
      entry.heading = heading_of(tag);
      static constexpr std::string_view kTooltip = "TOOLTIP:", kFormat = "tooltip:", kOnClick = "ONCLICK:";
      if (tag.substr(0, kOnClick.size()) == kOnClick) {   // a click's target: `ONCLICK:CHARACTER,32650`
        const std::string_view args = tag.substr(kOnClick.size());
        const std::size_t comma = args.find(',');
        TextLink click;
        click.kind = std::string(args.substr(0, comma));
        if (comma != std::string_view::npos) click.key = std::string(args.substr(comma + 1));
        entry.click = true;
        entry.click_index = result.clicks.size();
        result.clicks.push_back(std::move(click));
      } else if (tag.substr(0, kFormat.size()) == kFormat) {   // the format's own: `#tooltip:message_consolidation_names`
        TextLink link;
        link.kind = std::string(kFormatTooltip);
        link.key = std::string(tag.substr(kFormat.size()));
        entry.link = true;
        entry.line = lines.size() - 1;
        entry.link_index = lines.back().links.size();
        lines.back().links.push_back(std::move(link));
      } else if (tag.substr(0, kTooltip.size()) == kTooltip) {
        const std::string_view args = tag.substr(kTooltip.size());
        const std::size_t comma = args.find(',');
        TextLink link;
        link.kind = std::string(args.substr(0, comma));
        if (comma != std::string_view::npos) link.key = std::string(args.substr(comma + 1));
        entry.link = true;
        entry.line = lines.size() - 1;
        entry.link_index = lines.back().links.size();
        lines.back().links.push_back(std::move(link));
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
      std::string word = icon_word ? icon_word(name) : std::string();
      put(' ');
      if (word.empty() && concept_name()) {
        for (auto t = open.rbegin(); t != open.rend(); ++t) {
          if (!t->link) continue;
          const TextLink& link = lines[t->line].links[t->link_index];
          if (link.kind == "GAME_CONCEPT" && link.key.ends_with("_i")) word = concept_name()(link.key);
          break;
        }
        if (!word.empty()) lines.back().icon_names.emplace_back(lines.back().text.size(), word);
      }
      // an icon that is all of a link of another kind (`TOOLTIP:VASSAL_STANCE,courtly` around `courtly_icon`): what
      // the link is of
      if (word.empty() && link_name()) {
        std::size_t after = end + 1;
        while (after < raw.size() && raw[after] == ' ') after++;
        const bool alone = raw.substr(after, 2) == std::string_view("\x15!", 2);
        for (auto t = open.rbegin(); alone && t != open.rend(); ++t) {
          if (!t->link) continue;
          const TextLink& link = lines[t->line].links[t->link_index];
          if (link.kind != "GAME_CONCEPT" && !link.key.empty()) word = link_name()(link.kind, link.key);
          break;
        }
        if (!word.empty()) lines.back().icon_names.emplace_back(lines.back().text.size(), word);
      }
      if (word.empty() && icon_name()) word = icon_name()(name);
      // an icon right before an amount (past the tags it closes and opens, and spaces): what the amount is of
      if (word.empty() && amount_icon_name()) {
        std::size_t next = end + 1;
        for (bool moved = true; moved && next < raw.size();) {
          moved = false;
          if (raw[next] == ' ') { next++; moved = true; }
          else if (raw.substr(next, 2) == std::string_view("\x15!", 2)) { next += 2; moved = true; }
          else if (static_cast<unsigned char>(raw[next]) == 0x15) {   // an opening tag runs to a space
            const std::size_t space = raw.find(' ', next);
            if (space == std::string_view::npos) break;
            next = space + 1;
            moved = true;
          }
        }
        std::size_t digit = next;
        if (digit < raw.size() && (raw[digit] == '+' || raw[digit] == '-')) digit++;
        else if (raw.substr(digit, 3) == "\xE2\x88\x92") digit += 3;
        if (digit < raw.size() && raw[digit] >= '0' && raw[digit] <= '9') word = amount_icon_name()(name);
      }
      for (char w : word) put(w);
      // a space after the word, unless what follows it (past the tags it closes) is a comma or a full stop
      std::size_t next = end + 1;
      while (raw.substr(next, 2) == std::string_view("\x15!", 2)) next += 2;
      const bool stop = next < raw.size() && (raw[next] == ',' || raw[next] == '.');
      if (!word.empty() && !stop) put(' ');
      i = end + 1;
      continue;
    }
    if (c == '\n') {
      for (const OpenTag& t : open) {
        if (t.link) lines[t.line].links[t.link_index].label += ' ';
        if (t.click) result.clicks[t.click_index].label += ' ';
      }
      lines.emplace_back();
    } else {
      put(c);
    }
    i++;
  }

  for (TextLink& click : result.clicks) click.label = tidy(click.label);
  for (Line& line : lines) {
    for (auto it = line.icon_names.rbegin(); it != line.icon_names.rend(); ++it) {
      const auto& [at, word] = *it;
      std::size_t next = at + word.size();
      while (next < line.text.size() && (line.text[next] == ' ' || line.text[next] == '\t')) next++;
      // said once: the same words right after the icon, or right before it ("Personal Physician" and its icon)
      std::size_t before = at;
      while (before > 0 && (line.text[before - 1] == ' ' || line.text[before - 1] == '\t')) before--;
      if (line.text.compare(next, word.size(), word) == 0)
        line.text.erase(at, word.size());
      else if (before >= word.size() && line.text.compare(before - word.size(), word.size(), word) == 0)
        line.text.erase(before, at + word.size() - before);   // with the space before it ("Gold." not "Gold .")
    }
    for (TextLink& link : line.links) link.label = tidy(link.label);
    TextLine out;
    out.text = tidy(line.text);
    out.heading_level = line.any_plain ? 0 : line.heading;
    out.links = std::move(line.links);
    out.tags = std::move(line.tags);
    for (const TextLink& link : out.links) result.links.push_back(link);
    if (out.text.empty()) continue;   // its links (none have a label on an empty line) were still recorded above
    if (!result.text.empty()) result.text += '\n';
    result.text += out.text;
    result.lines.push_back(std::move(out));
  }
  return result;
}

std::string plain_game_text(std::string_view raw) { return clean_game_text(raw).text; }

namespace {
// How many bytes of `s` are its sign: 0, 1 ("+", "-") or 3 (U+2212).
std::size_t sign_size(std::string_view s) {
  if (s.starts_with("\xE2\x88\x92")) return 3;
  return !s.empty() && (s[0] == '+' || s[0] == '-') ? 1 : 0;
}
bool all_digits(std::string_view s, bool point) {
  if (s.empty()) return false;
  for (char c : s)
    if (!(c >= '0' && c <= '9') && !(point && c == '.')) return false;
  return true;
}
}  // namespace

bool is_number(std::string_view s) {
  s.remove_prefix(sign_size(s));
  // the game's shortened thousands and millions ("3.91K", "1.2M"), and a percentage ("0%")
  if (s.size() > 1 && (s.back() == 'K' || s.back() == 'M' || s.back() == '%')) s.remove_suffix(1);
  return all_digits(s, true);
}

bool is_fraction(std::string_view s) {
  const std::size_t slash = s.find('/');
  if (slash == std::string_view::npos) return false;
  auto trim = [](std::string_view v) {
    while (!v.empty() && v.front() == ' ') v.remove_prefix(1);
    while (!v.empty() && v.back() == ' ') v.remove_suffix(1);
    return v;
  };
  return is_number(trim(s.substr(0, slash))) && is_number(trim(s.substr(slash + 1)));
}

bool has_number(std::string_view line, std::string_view number) {
  if (number.empty()) return false;
  auto digit = [](char c) { return (c >= '0' && c <= '9') || c == '.' || c == ','; };
  for (std::size_t at = line.find(number); at != std::string_view::npos; at = line.find(number, at + 1)) {
    const bool before = at > 0 && digit(line[at - 1]);
    const bool after = at + number.size() < line.size() && digit(line[at + number.size()]);
    if (!before && !after) return true;
  }
  return false;
}

bool is_opinion(std::string_view s) {
  if (s == "0") return true;
  const std::size_t sign = sign_size(s);
  return sign > 0 && all_digits(s.substr(sign), false);
}

}  // namespace ck3::core
