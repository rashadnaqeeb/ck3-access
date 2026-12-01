#pragma once
// Groups whose full list is the game's own view. A window shows only so many of a kind (the character window: four
// modifiers, eight titles and claims, four diplomatic entries); "+N" on the button beside them is how many more, and
// the button opens the full list in another part of the window (the character window's `*_expanded` views, in place
// of its tabs). Opening such a group opens that view for the player, and the group reads every entry from it;
// closing the group, or leaving its Tab-stop, closes the view again (the user, 2026-11-20: "when you expand show
// all"). A view the player left open, or that another group's view replaced, is followed.
//
// One per screen. The screen says how to find a group's button and its view (they are found again on every press:
// no widget is kept), and calls leave() from its on_update with the stop focus is in.
#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "app/window_rows.h"
#include "core/graph_builder.h"

namespace ck3::app {

class ExpandableViews {
 public:
  using Find = std::function<game::Widget(const std::string& key)>;
  using AddEntry = std::function<void(core::GraphBuilder&, game::Widget entry)>;
  // `toggle_of`: a group's button; `view_of`: its full list's view (null when the window does not show it).
  // `keys`: every group's key, to tell when another group's view has taken the place.
  ExpandableViews(WindowRows& rows, Find toggle_of, Find view_of, std::vector<std::string> keys)
      : rows_(rows), toggle_of_(std::move(toggle_of)), view_of_(std::move(view_of)), keys_(std::move(keys)) {}

  // A group "title" (with its count, when `count_in_label`) in `stop`: the entries `shown` (each named by its
  // tooltip), or, while its view shows, every entry of the view through `add_entry` (by default: add_entry below).
  // `always_view`: the group opens its view whatever the count (a group that says no count of the rest).
  void group(core::GraphBuilder& b, const std::string& stop, const std::string& key, const std::string& title,
             const std::vector<game::Widget>& shown, game::Widget toggle, game::Widget view, bool count_in_label,
             bool always_view = false, AddEntry add_entry = {});
  // An entry of a full list: named by its tooltip's first line (as when the group is not opened), or, `by_text`, by
  // its texts (its name, then its description), the tooltip of what has one under Space.
  void add_entry(core::GraphBuilder& b, game::Widget entry, bool by_text);

  // A closed group of things the window shows as icons ("Traits, 6"), each read by its tooltip's first line. When the
  // window has a button of its own that shows them all (the traits' "Click to expand", `toggle_of(key)`), opening
  // the group presses it in if it is not, so the group reads every one; otherwise it opens and closes in the mod
  // alone.
  // `shows_all`: whether the window shows them all now (nullopt: it cannot be known, and nothing is pressed).
  void icon_group(core::GraphBuilder& b, const std::string& key, const std::string& title, const std::vector<game::Widget>& icons,
                  std::function<std::optional<bool>()> shows_all = {});

  // Focus is in `stop` now: a view the mod opened for a group of another stop is closed.
  void leave(const std::optional<core::Key>& stop);
  // CALLS THE ENGINE: closes the view of `key`, when the mod opened it and it still shows.
  void collapse(const std::string& key);
  // The group whose view the mod has open, and its stop (empty when none).
  const std::string& expanded() const { return expanded_key_; }
  const std::string& expanded_stop() const { return expanded_stop_; }
  // Whether the mod has closed a view the game still shows.
  bool closing() const { return !closing_key_.empty(); }
  // The window closed: the game forgets its views, and so do the groups.
  void reset();

  // The "+N" on a group's button: how many are not shown; 0 when it is not shown.
  static int extras_on(game::Widget toggle);
  static bool shown(game::Widget view) { return view && !game::hidden(view); }

 private:
  void open_view(const std::string& key, const std::string& stop);
  bool other_view_shown() const;
  static std::vector<game::Widget> view_entries(game::Widget view);

  WindowRows& rows_;
  Find toggle_of_, view_of_;
  std::vector<std::string> keys_;
  std::unordered_set<std::string> open_;   // the groups opened, the icon groups too
  std::unordered_set<std::string> view_groups_;   // the groups with a view (reset() closes them)
  std::unordered_set<std::string> shown_all_;     // icon groups whose show-all the mod pressed in this window
  std::string expanded_key_;               // the group whose full list the mod opened
  std::string expanded_stop_;              // its Tab-stop
  int opened_at_ = 0;                      // the game's frame when the mod pressed its button
  std::string closing_key_;                // the group the mod closed, while the game still shows it
};

}  // namespace ck3::app
