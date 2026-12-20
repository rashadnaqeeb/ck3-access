#include "app/item_nodes.h"
#include "game/record.h"

#include <climits>
#include <algorithm>
#include <functional>
#include <cmath>

#include "app/dropdown_list.h"
#include "app/speech.h"
#include "app/surface_screen.h"
#include "app/text_entry.h"
#include "core/controls.h"
#include "core/game_text.h"
#include "core/loc.h"
#include "game/text.h"
#include "core/overlay_screens.h"
#include "core/typeahead.h"

namespace ck3::app {
namespace {

// What a linked word opens: the game's own tooltip for its tag, as a document whose links can be followed in turn.
// `near` is the widget the link was read from, used only to give the game's handler a text widget to act for.
// `answers`: the answers to the text format's own links (`tooltip:KEY`) of the tooltip the link is in, asked while it
// was filled in (game::TooltipText).
using Answers = std::shared_ptr<const std::vector<std::pair<std::string, std::string>>>;
std::shared_ptr<core::TooltipDoc> doc_of(const game::TooltipText& tip, game::Widget near);

core::TooltipLink link_of(const core::TextLink& link, game::Widget near, const Answers& answers) {
  if (link.kind == core::kFormatTooltip) {
    // Asked of the text it is in, for the words' position: answered already when that text was a tooltip's (kept
    // with it), else asked now of `near` when that is the text itself (a link read from a widget's text). In a
    // tooltip that is only text the game shows the words in its default tooltip window, which carries no data of
    // the widget the tooltip came from (CPdxGuiContext::UpdateActiveTooltip only sets its text): it answers the key
    // with the game's global data alone, and so does the text engine.
    const std::string key = link.key;
    return {link.label, [key, near, answers]() -> std::shared_ptr<core::TooltipDoc> {
      if (answers)
        for (const auto& [k, answer] : *answers)
          if (k == key) return doc_of(game::TooltipText{answer, {}}, near);
      if (game::is_widget(near) && game::is_text(near)) return doc_of(game::format_link_tooltip_with_links(near, key), near);
      return doc_of(game::TooltipText{game::text::evaluate(key), {}}, near);
    }};
  }
  const std::string tag = link.key.empty() ? link.kind : link.kind + "," + link.key;
  return {link.label, [tag, near] { return doc_of(game::link_tooltip_with_links(near, tag), near); }};
}

std::shared_ptr<core::TooltipDoc> doc_of(const game::TooltipText& tip, game::Widget near) {
  const core::GameText text = core::clean_game_text(tip.text);
  if (text.lines.empty()) return nullptr;
  const Answers answers = tip.format_links.empty()
      ? nullptr
      : std::make_shared<const std::vector<std::pair<std::string, std::string>>>(tip.format_links);
  auto doc = std::make_shared<core::TooltipDoc>();
  for (std::size_t i = 0; i < text.lines.size(); i++) {
    core::TooltipRow row;
    row.text = text.lines[i].text;
    row.heading_level = text.lines[i].heading_level;
    row.header = i == 0 && row.heading_level != 0;
    for (const core::TextLink& link : text.lines[i].links) row.links.push_back(link_of(link, near, answers));
    // The words the game makes clickable on the line (`ONCLICK:CHARACTER,38838` around a holder's name): Enter does
    // what the game's click on them does, as on a text's row (the user, 2026-11-22); with several, a list of them.
    std::vector<core::TextLink> clicks;
    for (const std::string& tag : text.lines[i].tags) {
      if (tag.rfind("ONCLICK:", 0) != 0) continue;
      const std::string what = tag.substr(8);
      for (const core::TextLink& c : text.clicks)
        if ((c.key.empty() ? c.kind : c.kind + "," + c.key) == what) {
          clicks.push_back(c);
          break;
        }
    }
    if (!clicks.empty())
      row.activate = [clicks, spoken = row.text](core::Screen& page) {
        auto click = [clicks](int k) {
          if (k < 0 || k >= static_cast<int>(clicks.size())) return;
          const core::TextLink& c = clicks[static_cast<std::size_t>(k)];
          game::open_tag(c.key.empty() ? c.kind : c.kind + "," + c.key);
        };
        if (clicks.size() == 1) { click(0); return; }
        std::vector<std::string> labels;
        for (const core::TextLink& c : clicks) labels.push_back(c.label);
        core::ChoiceScreen::open(page, spoken, labels, -1, click);
      };
    doc->rows.push_back(std::move(row));
  }
  return doc;
}

// The linked words in the texts at and under a row's own widget ("Culture: Polabian" links Culture).
void row_links(game::Widget w, std::vector<core::TooltipLink>& out) {
  for (game::Widget t : game::every_where(w, [](game::Widget x) { return game::is_text(x); }))
    for (const core::TextLink& link : core::clean_game_text(game::raw_text(t)).links) out.push_back(link_of(link, t, nullptr));
}

// Whether two lines say the same thing: their punctuation, spacing and case aside ("Achievements, Not Available" is
// the tooltip's own first line "Achievements Not Available"; "Save to Cloud" is the check box's tooltip "Save to
// cloud").
bool same_text(const std::string& a, const std::string& b) {
  auto bare = [](const std::string& s) {
    std::string out;
    for (char c : s)
      if (c != ' ' && c != '\t' && c != '.' && c != '!' && c != ':' && c != ',' && c != ';') out += c;
    return out;
  };
  return core::text_util::to_lower_invariant(bare(a)) == core::text_util::to_lower_invariant(bare(b));
}

// One step of a slider: the game's own step, or a twentieth of the range when it names none.
void step_slider(game::Widget w, int sign) {
  if (!game::is_widget(w) || !game::is_slider(w) || game::disabled(w)) return;
  const game::SliderRange r = game::slider(w);
  const float step = r.step > 0 ? r.step : (r.max - r.min) / 20;
  game::set_slider(w, std::clamp(r.value + static_cast<float>(sign) * step, std::min(r.min, r.max), std::max(r.min, r.max)));
}

}  // namespace

namespace captions {
namespace {
bool unnamed(const game::Item& item) { return item.label.empty(); }
bool named_before(const game::Item& item) {
  return unnamed(item) && (item.kind == game::Kind::Edit || item.kind == game::Kind::Dropdown || item.kind == game::Kind::Slider);
}
bool named_after(const game::Item& item) { return unnamed(item) && item.kind == game::Kind::Toggle; }
bool is_text(const game::Item& item) { return item.kind == game::Kind::Text && !item.label.empty(); }
// The words after a check box name it when they are beside it: in the box around it or the one around that (the
// intrigue window's "You know no Secrets" follows a check box named only by its tooltip, three boxes away).
bool beside(const game::Item& toggle, const game::Item& text) {
  if (!toggle.widget || !text.widget) return true;   // rows with no widget (tests): their order is all there is
  const game::Widget box = game::parent(game::parent(toggle.widget));
  return !box || game::is_under(text.widget, box);
}
}  // namespace

std::string without_colon(std::string s) {
  for (const char* colon : {":", "\xEF\xBC\x9A"}) {
    const std::string_view c(colon);
    if (s.size() >= c.size() && s.compare(s.size() - c.size(), c.size(), c) == 0) s.erase(s.size() - c.size());
  }
  while (!s.empty() && s.back() == ' ') s.pop_back();
  return s;
}

std::string of(const std::vector<game::Item>& items, std::size_t i) {
  if (i >= items.size()) return {};
  // The words after a check box are that check box's: they do not also name a field that happens to come next
  // (Join Game's "Same Checksum" check box stands right before its unnamed search field).
  if (named_before(items[i]) && i > 0 && is_text(items[i - 1]) && !(i > 1 && named_after(items[i - 2])))
    return without_colon(items[i - 1].label);
  if (named_after(items[i]) && i + 1 < items.size() && is_text(items[i + 1]) && beside(items[i], items[i + 1]))
    return without_colon(items[i + 1].label);
  return {};
}

bool is_caption(const std::vector<game::Item>& items, std::size_t i) {
  if (i >= items.size() || !is_text(items[i])) return false;
  return (i + 1 < items.size() && named_before(items[i + 1])) ||
         (i > 0 && named_after(items[i - 1]) && beside(items[i - 1], items[i]));
}
}  // namespace captions

std::string ItemNodes::label(const std::vector<game::Item>& items, std::size_t i, int frame) {
  const std::string caption = captions::of(items, i);
  return caption.empty() ? label(items[i], frame) : caption;
}

void ItemNodes::open_tooltip(core::Screen& screen, game::Widget tip_from, game::Widget row) {
  std::shared_ptr<core::TooltipDoc> own = game::is_widget(tip_from) ? doc_of(game::tooltip_with_links(tip_from), tip_from) : nullptr;
  std::vector<core::TooltipLink> links;
  if (row && game::is_widget(row)) row_links(row, links);
  core::TooltipScreen::follow(screen, std::move(own), std::move(links));
}

core::TooltipLink ItemNodes::tooltip_link(std::string label, game::Widget tip_from) {
  return {std::move(label), [tip_from]() -> std::shared_ptr<core::TooltipDoc> {
            return game::is_widget(tip_from) ? doc_of(game::tooltip_with_links(tip_from), tip_from) : nullptr;
          }};
}

std::shared_ptr<core::TooltipDoc> ItemNodes::text_doc(const std::string& raw, game::Widget near) {
  return doc_of(game::TooltipText{raw, {}}, near);
}

void ItemNodes::open_text(core::Screen& screen, const std::string& raw, game::Widget near) {
  core::TooltipScreen::follow(screen, text_doc(raw, near), {});
}

std::string ItemNodes::tooltip_summary(game::Widget tip_from, const std::string& label, const std::string& also) {
  if (!game::is_widget(tip_from)) return {};
  const core::GameText tip = core::clean_game_text(game::tooltip(tip_from));
  const loc::Punctuation& p = loc::current().punctuation();
  std::string out;
  for (const core::TextLine& line : tip.lines) {
    if (same_text(line.text, label)) continue;   // a tooltip's title is usually the control's own name
    if (!also.empty() && same_text(line.text, also)) continue;
    if (!out.empty()) out += game::ends_sentence(out) ? p.words : p.sentence;
    out += line.text;
  }
  return out;
}

const std::vector<std::string>& ItemNodes::tip_lines(const std::string& key, game::Widget w, int frame) {
  // A button named by its tooltip was pressed: once the game has drawn a frame since, its tooltip says the new state.
  if (const auto r = refresh_after_.find(key); r != refresh_after_.end() && game::frame_passed_since(r->second)) {
    tip_labels_.erase(key);
    refresh_after_.erase(r);
  }
  auto it = tip_labels_.find(key);
  // Kept about two seconds: each key a little longer or shorter, so that the lines of a window read together are not
  // all asked again in the same frame (a window of 60 tooltips cost 8 ms every two seconds). And of the lines due
  // again, two are asked in a frame, the rest in the frames after (a portrait's tooltip costs 0.4 to 0.55 ms: a
  // family's worth due together was a 3 ms tick). A line never asked, or one a recording needs, is asked at once.
  // The two are those that have waited longest (seen due in the frame before): a window is built every sixth frame,
  // and taken in its own order its first lines were due again before its last ones had a turn, which then kept their
  // first answer for good (seen 2026-12-08: a brother named as the player, asked before the game had filled him in).
  struct Turn { int asked = INT_MAX; std::string key; };
  static int turn_frame = -1;
  static Turn turn[2], waiting[2];   // whose turn it is; the two asked longest ago of the lines seen due in this frame
  if (turn_frame != frame) {
    turn_frame = frame;
    for (int i = 0; i < 2; ++i) { turn[i] = std::move(waiting[i]); waiting[i] = Turn{}; }
  }
  const int lifetime = 100 + static_cast<int>(std::hash<std::string>{}(key) % 41);
  // A line not read for half a second was not on the screen (the window closed, or the row gone), and one whose widget
  // is another now is another row: what is kept was said of something else (a relative's window closed and the
  // player's opened named the player's brother by the relative's, at the same place in the window).
  constexpr int kGone = 30;
  const bool fresh_needed = it == tip_labels_.end() || it->second.generation != game::record::generation() ||
                            it->second.widget != w || frame - it->second.used > kGone;
  const bool due = !fresh_needed && frame - it->second.frame > lifetime;
  const bool its_turn = due && (turn[0].key == key || turn[1].key == key);
  if (due && !its_turn && waiting[0].key != key && waiting[1].key != key) {
    const int asked = it->second.frame;
    if (asked < waiting[0].asked) { waiting[1] = std::move(waiting[0]); waiting[0] = Turn{asked, key}; }
    else if (asked < waiting[1].asked) waiting[1] = Turn{asked, key};
  }
  if (fresh_needed || its_turn) {
    std::vector<std::string> lines;
    std::vector<core::TextLine> full = core::clean_game_text(game::tooltip(w)).lines;
    for (const core::TextLine& line : full) lines.push_back(line.text);
    it = tip_labels_.insert_or_assign(key, TipLabel{std::move(lines), std::move(full), frame, game::record::generation(), frame, w}).first;
  }
  it->second.used = frame;
  return it->second.lines;
}

const std::vector<core::TextLine>& ItemNodes::tip_text_lines(const std::string& key, game::Widget w, int frame) {
  tip_lines(key, w, frame);
  return tip_labels_[key].full;
}

void ItemNodes::refresh_after_press(const std::string& key) { refresh_after_[key] = game::frame_counter(); }

std::string ItemNodes::tip_line(const std::string& key, game::Widget w, int frame) {
  const std::vector<std::string>& lines = tip_lines(key, w, frame);
  return lines.empty() ? std::string() : lines[0];
}

std::string ItemNodes::label(const game::Item& item, int frame) {
  if (!item.label.empty()) return item.label;
  return tip_line(item.key, item.widget, frame);
}

core::NodeVtablePtr ItemNodes::node(const game::Surface& surface, const game::Item& item, const std::string& label,
                                    const RowExtras& extras) {
  namespace controls = core::controls;
  const game::Widget w = item.widget;
  const game::Kept kept = game::keep(w);   // what an action acts on, checked to be the same widget then
  const game::Widget tip_from = extras.tooltip_from ? extras.tooltip_from : w;
  core::Screen* screen = &screen_;
  auto tooltip = [screen, tip_from, w] { open_tooltip(*screen, tip_from, w); };
  const std::string spoken = label.empty() && item.button ? loc::text("fallback.unlabelled") : label;
  auto name = [spoken] { return spoken; };
  auto enabled = [w] { return !(game::is_widget(w) && game::disabled(w)); };
  core::NodeVtablePtr vt;

  switch (item.kind) {
    case game::Kind::Text: {
      vt = controls::text(name, tooltip);
      // Words the game makes clickable (`ONCLICK:`: a memory's "Bébinn Briain" opens her): Enter does what a click on
      // them does (the user, 2026-11-20); with several, a list of them to pick from.
      if (game::is_text(w)) {
        std::vector<core::TextLink> clicks = core::clean_game_text(game::raw_text(w)).clicks;
        if (!clicks.empty()) {
          const std::string key = surface.widget ? game::path(surface.widget, w) : std::string();
          const game::Surface surf = surface;
          vt->on_activate = [screen, key, surf, spoken, clicks] {
            auto click = [key, surf, clicks](int i) {
              game::Widget t = surf.widget && game::is_widget(surf.widget) ? game::resolve(surf.widget, key) : nullptr;
              if (t && i >= 0 && i < static_cast<int>(clicks.size()))
                game::click_tag(t, clicks[static_cast<std::size_t>(i)].kind + "," + clicks[static_cast<std::size_t>(i)].key);
            };
            if (clicks.size() == 1) { click(0); return; }
            std::vector<std::string> labels;
            for (const core::TextLink& c : clicks) labels.push_back(c.label);
            core::ChoiceScreen::open(*screen, spoken, labels, -1, click);
          };
        }
      }
      break;
    }
    case game::Kind::Button: {
      // A button named by its tooltip ("Sort Order: Ascending") says its new state once pressed: its tooltip is
      // asked again after the game's next frame (the user, 2026-11-20: "the mod should read descending").
      const bool tip_named = item.label.empty() && !label.empty();
      const std::string key = item.key;
      vt = controls::button(name, [this, kept, tip_named, key] {
        const game::Widget b = game::still(kept);
        if (!(b && game::is_button(b) && !game::disabled(b))) return;
        game::click(b);
        if (tip_named) refresh_after_[key] = game::frame_counter();
      }, enabled);
      // A button can change its caption under focus (the credits' Pause becomes Continue when pressed): the new
      // one is spoken when it comes. Every render makes the node afresh from the caption of the moment.
      if ((!item.label.empty() && label == item.label) || tip_named) vt->announcements[0].live = true;
      // Backspace or Delete: the game's right-click (dismiss an alert or a message, a portrait's interactions).
      vt->on_secondary = [kept] {
        if (const game::Widget b = game::still(kept); b && game::is_button(b) && !game::disabled(b)) game::right_click(b);
      };
      if (item.selected)
        vt->announcements.push_back(controls::selected_part(
            [w] { return game::is_widget(w) && game::is_button(w) && game::pressed_in(w).value_or(false); }));
      break;
    }
    case game::Kind::Toggle:
      // The game shows a click's effect a frame later: the new value is spoken when it arrives, not guessed.
      vt = controls::toggle(name, [w] { return game::toggle_checked(w); },
                            [kept] {
                              if (const game::Widget b = game::still(kept); b && game::is_button(b) && !game::disabled(b)) game::click(b);
                            },
                            enabled, {}, false);
      break;
    case game::Kind::Slider: {
      const game::Widget shown = extras.value_text;
      const std::string fallback = item.value;
      auto value = [w, shown, fallback] {
        if (shown && game::is_widget(shown) && game::is_text(shown)) return game::speakable(game::raw_text(shown));
        if (game::is_widget(w) && game::is_slider(w)) return game::describe(w, {}).value;
        return fallback;
      };
      vt = controls::slider(name, value, [kept](int sign, bool) { step_slider(game::still(kept), sign); }, enabled, {}, {}, {}, true);
      break;
    }
    case game::Kind::Dropdown: {
      const game::Surface where{nullptr, surface.layer, surface.name, 0, false};   // the names only, never the widget
      const std::string key = item.key, fallback = item.value;
      auto value = [w, fallback] {
        return game::is_widget(w) && game::is_dropdown(w) ? game::dropdown_value(w) : fallback;
      };
      auto open_list = [screen, where, key, spoken] { dropdown_list::open(*screen, where, key, spoken); };
      vt = controls::dropdown(name, value, open_list, enabled);
      break;
    }
    case game::Kind::Edit: {
      const game::Surface where{nullptr, surface.layer, surface.name, 0, false};
      const std::string key = item.key;
      auto value = [w] { return game::is_widget(w) && game::is_editbox(w) ? game::raw_text(w) : std::string(); };
      auto edit = [screen, where, key, spoken] { text_entry::begin(*screen, where, key, spoken); };
      vt = controls::text_field(name, value, edit, enabled);
      break;
    }
  }
  vt->on_tooltip = tooltip;
  // Read after the row, once focus is on it: what the screen says about it ("Requires restart"), then its tooltip.
  // Asked of the game only when the row is spoken, never for every row of every render.
  const std::string description = extras.description, named_from = extras.named_from;
  vt->announcements.push_back(controls::tooltip_part([tip_from, spoken, description, named_from] {
    const std::string tip = tooltip_summary(tip_from, spoken, named_from);
    if (description.empty() || tip.empty()) return description + tip;
    return description + loc::current().punctuation().list + tip;
  }));
  return vt;
}

}  // namespace ck3::app
