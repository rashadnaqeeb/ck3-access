#include "app/expandable_views.h"

#include <cctype>
#include <cstdlib>

#include "core/controls.h"
#include "core/loc.h"
#include "core/message_builder.h"

namespace ck3::app {

using game::Widget;
namespace controls = core::controls;

int ExpandableViews::extras_on(Widget toggle) {
  if (!toggle) return 0;
  for (Widget t : game::texts_under(toggle)) {
    const std::string s = game::speakable(game::raw_text(t));
    if (s.size() > 1 && s[0] == '+' && std::isdigit(static_cast<unsigned char>(s[1]))) return std::atoi(s.c_str() + 1);
  }
  return 0;
}

// The view's entries. Every full list is laid out alike: its heading (a text) above the box of its data model; the
// entries are that box's children, however few. A view not laid out so: the children of the widget in it with the
// most shown children.
std::vector<Widget> ExpandableViews::view_entries(Widget view) {
  std::vector<Widget> look{view};
  for (std::size_t i = 0; i < look.size() && i < 200; ++i) {
    const std::vector<Widget> kids = game::shown_children(look[i]);
    Widget box = nullptr;
    int boxes = 0;
    bool heading = false;
    for (Widget k : kids) {
      if (game::is_text(k)) heading = true;
      else if (!game::shown_children(k).empty()) { box = k; ++boxes; }   // spacers hold nothing
    }
    if (heading && boxes == 1) return game::shown_children(box);
    for (Widget k : kids) look.push_back(k);
  }
  std::vector<Widget> best;
  std::vector<std::pair<Widget, int>> deep{{view, 0}};
  for (std::size_t i = 0; i < deep.size() && i < 400; ++i) {
    std::vector<Widget> kids = game::shown_children(deep[i].first);
    if (kids.size() > best.size()) best = kids;
    if (deep[i].second < 12)
      for (Widget k : kids) deep.emplace_back(k, deep[i].second + 1);
  }
  return best;
}

void ExpandableViews::group(core::GraphBuilder& b, const std::string& stop, const std::string& key, const std::string& title,
                            const std::vector<Widget>& shown_entries, Widget toggle, Widget view, bool count_in_label,
                            bool always_view, AddEntry add) {
  view_groups_.insert(key);
  b.note_reference(toggle);   // the group's header stands for it ("+3", "Click to expand")
  if (shown_entries.empty() || title.empty()) return;
  // A group that says no count of the rest opens its full list every time.
  const int extras = always_view ? 1 : extras_on(toggle);
  const bool expanded = shown(view);
  // The view the mod opened was taken by another (the player opened Show all elsewhere): the group closes.
  if (expanded_key_ == key && !expanded && opened_at_ && game::frame_passed_since(opened_at_) && other_view_shown()) {
    expanded_key_.clear();
    open_.erase(key);
  }
  // Shown and not opened by the mod (the window was left with it open, or the core restarted): the group's own, as
  // if opened here, so leaving its Tab-stop closes it.
  if (!expanded && closing_key_ == key) closing_key_.clear();   // the game has closed it
  if (expanded && expanded_key_.empty() && closing_key_ != key) {
    expanded_key_ = key;
    expanded_stop_ = stop;
    open_.insert(key);
  }
  const std::string label = count_in_label && !always_view
                                ? title + loc::current().punctuation().list +
                                      std::to_string(shown_entries.size() + static_cast<std::size_t>(extras))
                                : title;
  auto header = controls::group([label] { return label; });
  header->on_expand = [this, key, stop, extras, has_toggle = toggle != nullptr] {
    open_.insert(key);
    if (extras > 0 && has_toggle) open_view(key, stop);
  };
  header->on_collapse = [this, key] { open_.erase(key); collapse(key); };
  b.begin_group(core::ControlId::structural(core::Key(rows_.prefix() + "group:" + key)), header, open_.count(key) != 0);
  if (expanded && expanded_key_ == key) {
    for (Widget e : view_entries(view)) {
      if (add) add(b, e);
      else add_entry(b, e, count_in_label);
    }
  } else {
    for (Widget w : shown_entries) rows_.add_tip(b, w);
  }
  b.end_group();
}

void ExpandableViews::add_entry(core::GraphBuilder& b, Widget entry, bool by_text) {
  const Widget tip = rows_.tooltip_holder(entry, 32);
  if (tip && !by_text) { rows_.add_tip(b, entry); return; }
  Widget first = nullptr;
  std::string label;
  core::MessageBuilder rest;
  for (Widget t : game::texts_under(entry)) {
    const std::string s = game::speakable(game::raw_text(t));
    if (s.empty()) continue;
    if (!first) { first = t; label = s; }
    else rest.list_item().fragment(s);
  }
  if (!first) return;
  RowExtras extras;
  extras.description = rest.build();
  extras.tooltip_from = tip;
  rows_.add(b, rows_.item_of(first), label, extras);
}

void ExpandableViews::icon_group(core::GraphBuilder& b, const std::string& key, const std::string& title,
                                 const std::vector<Widget>& icons, std::function<std::optional<bool>()> shows_all) {
  if (icons.empty()) return;
  const std::string label = title + loc::current().punctuation().list + std::to_string(icons.size());
  auto header = controls::group([label] { return label; });
  b.note_reference(toggle_of_(key));   // the header stands for it
  // Pressed when the group opens, and once more in a window that opens with the group already open (the game shows
  // the first few again each time the window opens); never twice in one window, which would fold them again.
  auto show_all = [this, key, shows_all] {
    const Widget toggle = toggle_of_(key);
    if (!shown_all_.count(key) && toggle && game::is_button(toggle) && !game::disabled(toggle) && shows_all &&
        shows_all() == false) {
      game::click(toggle);
      shown_all_.insert(key);
    }
  };
  if (open_.count(key)) show_all();
  header->on_expand = [this, key, show_all] {
    open_.insert(key);
    show_all();
  };
  header->on_collapse = [this, key] { open_.erase(key); };
  b.begin_group(core::ControlId::structural(core::Key(rows_.prefix() + "group:" + key)), header, open_.count(key) != 0);
  for (Widget w : icons) rows_.add_tip(b, w);
  b.end_group();
}

bool ExpandableViews::other_view_shown() const {
  for (const std::string& k : keys_)
    if (k != expanded_key_ && shown(view_of_(k))) return true;
  return false;
}

void ExpandableViews::open_view(const std::string& key, const std::string& stop) {
  const Widget toggle = toggle_of_(key);
  if (!toggle || !game::is_button(toggle) || game::disabled(toggle)) return;
  if (shown(view_of_(key))) { expanded_key_ = key; expanded_stop_ = stop; return; }
  game::click(toggle);
  expanded_key_ = key;
  expanded_stop_ = stop;
  opened_at_ = game::frame_counter();
}

void ExpandableViews::collapse(const std::string& key) {
  if (expanded_key_ != key) return;
  const std::string k = expanded_key_;
  expanded_key_.clear();
  opened_at_ = 0;
  open_.erase(k);
  if (!shown(view_of_(k))) return;
  const Widget toggle = toggle_of_(k);
  if (toggle && game::is_button(toggle) && !game::disabled(toggle)) {
    game::click(toggle);
    closing_key_ = k;   // until the game hides it, it is not taken for one left open
  }
}

void ExpandableViews::leave(const std::optional<core::Key>& stop) {
  if (!expanded_key_.empty() && stop && *stop != core::Key(expanded_stop_)) collapse(expanded_key_);
}

void ExpandableViews::reset() {
  for (const std::string& k : view_groups_) open_.erase(k);
  shown_all_.clear();
  expanded_key_.clear();
  closing_key_.clear();
  opened_at_ = 0;
}

}  // namespace ck3::app
