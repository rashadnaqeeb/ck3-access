#include "core/overlay_screens.h"

#include <format>

#include "core/controls.h"
#include "core/graph_builder.h"
#include "core/loc.h"
#include "core/message_builder.h"

namespace ck3::core {

// ---- ChoiceScreen ----

void ChoiceScreen::open(Screen& from, std::string title, std::vector<std::string> options, int current,
                        std::function<void(int)> on_select, std::function<void(int)> tooltip,
                        std::vector<std::string> descriptions) {
  from.deepest()->push_child(std::make_unique<ChoiceScreen>(std::move(title), std::move(options), current,
                                                            std::move(on_select), std::move(tooltip),
                                                            std::move(descriptions)));
}

ChoiceScreen::ChoiceScreen(std::string title, std::vector<std::string> options, int current,
                           std::function<void(int)> on_select, std::function<void(int)> tooltip,
                           std::vector<std::string> descriptions)
    : title_(std::move(title)), options_(std::move(options)), descriptions_(std::move(descriptions)),
      current_(current), on_select_(std::move(on_select)), tooltip_(std::move(tooltip)) {}

void ChoiceScreen::close() {
  if (Screen* p = parent()) p->remove_child();  // retired, not destroyed, until the next tick (Screen::remove_child)
}

std::vector<ScreenAction> ChoiceScreen::actions() {
  // Back closes the list without changing the value.
  return {{std::string(action_ids::Back), [this] { close(); }}};
}

void ChoiceScreen::build(GraphBuilder& b) {
  const int count = static_cast<int>(options_.size());
  for (int i = 0; i < count; i++) {
    // A snapshot is safe: the list is short-lived (a fresh one per opening, closed by the selection itself), so the
    // selected state cannot change while it lives.
    auto vt = controls::choice_option(
        [this, i] { return options_[static_cast<std::size_t>(i)]; }, [this, i] { return i == current_; },
        [this, i] {
          auto pick = on_select_;  // the closure outlives nothing it needs: copy, then close
          if (pick) pick(i);
          close();
        },
        controls::position(i + 1, count));
    if (tooltip_) vt->on_tooltip = [this, i] { tooltip_(i); };
    if (static_cast<std::size_t>(i) < descriptions_.size() && !descriptions_[static_cast<std::size_t>(i)].empty())
      vt->announcements.push_back(controls::tooltip_part([this, i] { return descriptions_[static_cast<std::size_t>(i)]; }));
    b.add_item(ControlId::structural(Key("choice:" + std::to_string(i))), vt);
  }
  if (current_ >= 0 && current_ < count) b.set_start(ControlId::structural(Key("choice:" + std::to_string(current_))));
}

// ---- TooltipScreen ----

void TooltipScreen::open(Screen& from, TooltipDoc doc) {
  from.deepest()->push_child(std::make_unique<TooltipScreen>(std::move(doc)));
}

void TooltipScreen::open_menu(Screen& from, std::string title, std::vector<TooltipLink> links) {
  if (links.empty()) return;
  from.deepest()->push_child(std::make_unique<TooltipScreen>(std::move(title), std::move(links)));
}

void TooltipScreen::follow(Screen& from, std::shared_ptr<TooltipDoc> own, std::vector<TooltipLink> links) {
  const std::size_t targets = (own ? 1 : 0) + links.size();
  if (targets == 0) {
    if (speak_) speak_(loc::text("nav.no_tooltip"));
    return;
  }
  if (own && links.empty()) { open(from, std::move(*own)); return; }
  if (!own && links.size() == 1) {
    if (auto doc = links[0].open ? links[0].open() : nullptr) open(from, std::move(*doc));
    else if (speak_) speak_(loc::text("nav.no_tooltip"));
    return;
  }
  std::vector<TooltipLink> all;
  if (own) all.push_back({loc::text("tooltip.view"), [own] { return own; }});
  for (TooltipLink& l : links) all.push_back(std::move(l));
  open_menu(from, loc::text("tooltip.links_title"), std::move(all));
}

TooltipScreen::TooltipScreen(TooltipDoc doc) : is_doc_(true), doc_(std::move(doc)) {}
TooltipScreen::TooltipScreen(std::string title, std::vector<TooltipLink> links)
    : is_doc_(false), title_(std::move(title)), links_(std::move(links)) {}

std::string TooltipScreen::summary(std::size_t i) {
  if (i >= links_.size()) return {};
  if (summaries_.size() != links_.size()) summaries_.assign(links_.size(), std::nullopt);
  if (!summaries_[i]) {
    std::string out;
    auto open_link = links_[i].open;
    if (std::shared_ptr<TooltipDoc> doc = open_link ? open_link() : nullptr) {
      const loc::Punctuation& p = loc::current().punctuation();
      // Lines joined as sentences, without doubling a line's own closing punctuation.
      auto ends_sentence = [](const std::string& t) {
        if (t.empty()) return true;
        const char c = t.back();
        if (c == '.' || c == '!' || c == '?' || c == ':' || c == ';') return true;
        for (const char* full : {"\xE3\x80\x82", "\xEF\xBC\x81", "\xEF\xBC\x9F", "\xEF\xBC\x9A"})   // 。！？：
          if (t.size() >= 3 && t.compare(t.size() - 3, 3, full) == 0) return true;
        return false;
      };
      for (const TooltipRow& row : doc->rows) {
        if (row.text.empty() || row.text == links_[i].label) continue;   // the page's title is often the entry's name
        std::size_t start = 0;
        while (start <= row.text.size()) {
          std::size_t end = row.text.find('\n', start);
          if (end == std::string::npos) end = row.text.size();
          const std::string line = row.text.substr(start, end - start);
          if (!line.empty()) out += (out.empty() ? "" : ends_sentence(out) ? p.words : p.sentence) + line;
          start = end + 1;
        }
      }
    }
    summaries_[i] = out;
  }
  return *summaries_[i];
}

std::vector<ScreenAction> TooltipScreen::actions() {
  // Back steps out one level (pops this page), or closes the reader at the first page.
  return {{std::string(action_ids::Back), [this] { if (Screen* p = parent()) p->remove_child(); }}};
}

void TooltipScreen::build(GraphBuilder& b) {
  // Keys are per page instance: each drill level is its own screen with its own focus memory.
  const std::string k = std::format("tt:{:x}:", reinterpret_cast<std::uintptr_t>(this));
  if (!is_doc_) {
    // CK3 addition (the user, 2026-11-20): each entry reads like any row, its page summarized after its name (asked
    // once, when first spoken); Enter or Space opens the page itself.
    if (summaries_.size() != links_.size()) summaries_.assign(links_.size(), std::nullopt);
    b.push_context(title_);
    for (std::size_t i = 0; i < links_.size(); i++) {
      auto follow_link = [this, i] {
        auto open_link = links_[i].open;
        if (auto doc = open_link ? open_link() : nullptr) open(*this, std::move(*doc));
        else if (speak_) speak_(loc::text("nav.no_tooltip"));
      };
      auto vt = controls::button([this, i] { return links_[i].label; }, follow_link);
      vt->on_tooltip = follow_link;
      vt->announcements.push_back(controls::tooltip_part([this, i] { return summary(i); }));
      b.add_item(ControlId::structural(Key(k + "link:" + std::to_string(i))), vt);
    }
    b.pop_context();
    return;
  }

  int n = 0;
  bool any_body = false;
  auto emit = [&](std::string text, std::size_t row_index) {
    auto vt = std::make_shared<NodeVtable>();
    vt->control_type = &controls::types::text;
    const int level = doc_.rows[row_index].heading_level;
    vt->announcements = {NodeAnnouncement([text, level] {
      if (level <= 0) return text;
      MessageBuilder m;
      m.list_item().fragment(text).list_item().fragment(loc::text("role.heading_level", {{"level", std::to_string(level)}}));
      return m.build();
    })};
    vt->search_text = [text] { return text; };
    // Every row answers Space: its links are followed, or "no tooltip" is spoken.
    vt->on_tooltip = [this, row_index] { follow(*this, nullptr, doc_.rows[row_index].links); };
    if (doc_.rows[row_index].activate) vt->on_activate = [this, row_index] { doc_.rows[row_index].activate(*this); };
    b.add_item(ControlId::structural(Key(k + "r" + std::to_string(n++))), vt);
  };
  for (std::size_t r = 0; r < doc_.rows.size(); r++) {
    const TooltipRow& row = doc_.rows[r];
    if (row.text.empty()) continue;
    if (!row.header) any_body = true;
    // Plain multi-line text with nothing to follow splits into one row per line, so each reads on its own.
    if (row.links.empty() && row.heading_level == 0 && row.text.find('\n') != std::string::npos) {
      std::size_t start = 0;
      while (start <= row.text.size()) {
        std::size_t end = row.text.find('\n', start);
        if (end == std::string::npos) end = row.text.size();
        std::string line = row.text.substr(start, end - start);
        const auto first = line.find_first_not_of(" \t\r"), last = line.find_last_not_of(" \t\r");
        if (first != std::string::npos) emit(line.substr(first, last - first + 1), r);
        start = end + 1;
      }
      continue;
    }
    emit(row.text, r);
  }
  // Nothing but the name line: say so, instead of a page that reads a name and ends.
  if (!any_body)
    b.add_item(ControlId::structural(Key(k + "empty")), controls::text([] { return loc::text("tooltip.empty"); }));
}

}  // namespace ck3::core
