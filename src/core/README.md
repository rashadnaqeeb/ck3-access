# The engine-free core

Nothing in this folder may include a game type or a platform header. It builds on the Mac and on Windows and is
covered by `tests/` (`cmake --build build/mac --target check`).

Origin: copied from Grimdark's `src/core` (Austin Hicks, zlib licence, `third_party/grimdark-LICENSE.txt`), which is
itself a C++ port of wotr-access's UI model (Bradley Renshaw, zlib licence, `third_party/wotr-access-LICENSE.txt`).
These files are altered versions of both. wotr-access's behaviour is the spec.

Changes from Grimdark's files are listed here as they are made.

- Namespace `gd::core` became `ck3::core`.
- `strings.h` / `strings.cpp` (English-only wording) are gone. The mod's words come from `loc.h`: flat JSON per
  language under `locale/`, late-resolving `loc::Message`, plural forms and joining rules per language.
  `MessageBuilder` joins with the language's separators instead of a literal comma and space.
- Brought back to wotr-access where Grimdark had gone its own way: the edge of a list is silent (no repeat of the
  focused item); Home and End run along the vertical axis only; only letters start a type-ahead search; a screen can
  declare its initial Tab-stop (`Screen::initial_focus_stop`); type-ahead matches game text with its markup removed
  (`NavigatorHost::plain_text`).
- Removed, as Grimdark's own additions: tooltip line stepping (`collect_lines`, `ui.tooltipLineNext` / `Prev`), the
  long tooltip (`on_tooltip_detail`), compare (`on_compare`), the per-node `on_focus` hook, `Screen::switch_tab`.
- Kept from Grimdark, because C++ needs them: the navigator never holds a node pointer across renders (it holds the
  id and the remembered path), and it rerenders before rebaselining the live watch after an activation.
- Type-ahead folding and letter tests cover Cyrillic, Greek and fullwidth Latin as well as Latin; `is_letter` knows
  the scripts of the nine languages the game ships.
- Input: action labels and groups are `loc::Message`; modifier names come from the locale; the categories are this
  game's (Global, UI, Map, InGame, Windows, Settings).
- New, ported from wotr-access's C# (Grimdark has no equivalent or does it differently): `controls.h` (the control
  type registry and node factories, from `src/UI/ControlTypes.cs` and `src/UI/GraphNodes.cs`), `graph_sheet.h`
  (tables, from `src/UI/GraphSheet.cs`), `overlay_screens.h` (the dropdown's option list and the tooltip reader,
  from `src/Screens/ChoiceSubmenuScreen.cs`, `src/Screens/TooltipScreen.cs`, `src/UI/Tooltips/TooltipFlowBuilder.cs`).
  The tooltip reader takes an engine-free `TooltipDoc` (rows, heading levels, links); the game layer builds it.
- A removed child screen is retired until the next tick instead of destroyed at once, and the key graph copies an
  action before running it: a screen that closes itself from its own action (a list on Enter) must not free the
  code that is running. The navigator checks that its graph still exists after an activation.
- For a game that only shows a change a frame after the key that made it (CK3's data-bound widgets): a live
  announcement part can be `urgent`, spoken interrupting when it changes; `controls::slider` takes
  `value_settles_later` (the value is then a live, urgent part and nothing stale is read back at once) and
  `controls::tab` takes `announce_on_activate` (as `controls::toggle` already did).
- `ChoiceScreen` can carry a description per option, read after the option like a tooltip (a game rule's
  settings each explain themselves).
- `controls::text_field` and the `edit` control type (wotr-access: `CharGenNodes.TextField`), and `text_entry.h`:
  what to say for a change of a field's text (wotr-access's `TextEntry.Echo`) and for a move of its caret (new).
  The typing itself is the game layer's (`src/app/text_entry.h`). Unlike wotr-access, a character typed is NOT
  echoed (the screen reader echoes keys itself), and a deletion says the characters alone, without "deleted" (the
  user, 2026-11-20); a paste is still said.
- `game_text.h` (new, 2026-11-18; nothing of Grimdark's or wotr-access's): the game's formatted text made speakable
  (tags removed, `TOOLTIP:` tags as links, lines with their heading levels, icons said by words the game layer
  supplies: `set_concept_name`, `set_icon_name`, `set_amount_icon_name`, `set_link_name`), and the tests for the
  game's printed numbers (`is_number`, `is_fraction`, `is_opinion`, `has_number`).
- A control's description (the `tooltip` kind) is read last, after the position ("..., 2 of 5, <description>"):
  this game's tooltips run to several sentences. wotr-access reads it before the position.
- `GraphBuilder::empty()` (nothing declared yet), for a screen's base class to notice a model that built nothing
  (`src/app/modelled_screen.h`).
- `GraphBuilder::discard()`: everything declared so far thrown away, for a screen's base class to drop the half
  reading of a model that turned out not to fit (only the fallback that takes over is heard).
- The navigator's WANTED landing (new, 2026-11-19): a screen's `initial_focus_stop`, or the place the player left
  it, that is not in the first render is landed on (and announced) when it appears, until the player's first key
  or the screen's own `focus_node` / `focus_stop`. wotr-access honours `InitialFocusStop` on the first content
  only; a game whose menu fades in after the rest of its screen needed more.
- `GraphNavigator::dump(contexts)`: the debug dump can say what each row is under and its region; the regression
  walk (`tools/walk.py`) compares screens by it.
- `Screen::on_focus` does not say the screen's name when focus comes back from the screen's own child (a text
  field typed into, a dropdown's list, a tooltip page): the player never left the window (2026-11-20).
- `KeySource::other()` (2026-11-20): a modifier the mod binds nothing to is down (Command on the Mac with a key that
  is not an arrow); no chord matches then. `Chord::display` no longer calls Ctrl "Command" on the Mac.
- `TextLink` kind `kFormatTooltip` (2026-11-20): the text format's own `tooltip:KEY` tag is a link too.
- Tables (2026-11-20): `GraphSheet::headings` (a row of column headings above the data rows, after Civ V Access's
  BaseTable: Up from the first row reaches it, Enter on a heading sorts by it, no header labels along it, left out of
  the type-ahead); `GraphBuilder::connect_lazy` and `Transition::label_fn` (an edge label read when the edge is
  crossed: a sheet's row names, which can cost a call into the game, are no longer read for every row on every
  render); `GraphBuilder::copy_edge` (a heading leaves the table upward where the first heading does); the
  type-ahead's scope from a table's row is that table's rows alone (its landing group).
- Enter on a group with no action of its own opens it, and closes it when open (the user, 2026-11-20), as Right and
  Left do.
- The tooltip reader's chooser (CK3 addition, 2026-11-20): each entry reads its page summarized after its name, and
  Space on an entry opens it as Enter does.
- After Back, a focus landing the screen did not ask for is not spoken until the next key or a focus the screen
  requests (2026-11-20): the game empties a closing window before it goes. The quiet ends when that screen closes
  (the same window opened again is heard at once).
- `GameText::clicks` (CK3 addition, 2026-11-20): a text's `ONCLICK:` targets with their words, apart from the
  tooltips.
- `GraphBuilder::push_level` (CK3 addition, 2026-11-20): a context with no words, so the rows under it are counted
  among themselves (Memories: three rows above the list and three below, each "n of 3").
- A row of several members entered from above or below lands on its selected member, else its first
  (`GraphBuilder::row_landing`, CK3 addition 2026-11-20; wotr lands on the first).
- `Screen::before_tab` (CK3 addition, 2026-11-20): a screen can take Tab or Shift+Tab before focus moves, and move
  focus itself once its parts have changed (the character window's full lists hide the tabs, the next stop).
- `NodeVtable::on_reveal` and `GraphNavigator::reveal_focused` (CK3 addition, 2026-11-21): a row with no widget
  of its own (read from the game's data) brings itself into view when focus lands on it; a table's cells inherit
  their row's. It replaced the per-screen hooks the host called.
- `map_tree.h` (new, 2026-11-21): the map's title tree for the hub's Map stop; nothing of Grimdark's or wotr-access's.
- `json.h` (new, 2026-11-21, moved from the launcher): a JSON reader and writer for the launcher's files, the mod's
  settings file and the replay's snapshots; nothing of Grimdark's or wotr-access's.
- Type-ahead ignores letters typed with Shift held (CK3 change, 2026-11-22, the user's): Shift with a letter is a
  shortcut's (the map's Shift+S), never a capital to search for. wotr-access searches them.
- `TooltipRow::activate` (CK3 addition, 2026-11-22): Enter on a tooltip page's row clicks what the game made
  clickable in its line (a holder's name opens his window); wotr-access's page rows only follow links.
- `map_fields.h` (new, 2026-11-22): the map rows' layouts for the mod settings; nothing of Grimdark's or wotr-access's.
- `GraphBuilder::references` and `note_reference` (CK3 addition, 2026-12-01): every reference a build was handed,
  a collapsed group's swallowed rows included, and the game objects a screen accounts for without a node: what a
  modelled screen's sweep (`src/app/modelled_screen.h`) takes as read.
- `settings.h` (new, 2026-12-01): a port of wotr-access's `src/Settings` (Setting, CategorySetting, BoolSetting,
  IntSetting, ChoiceSetting, ModSettings' file with its version and kept unknown keys); the file I/O is the host's.
  Since 2026-12-02 also BindingSetting (`settings::Binding`, an input action's chords) and a category's
  IncludeInPath (`Category`'s `in_path`). Not ported yet: the nullable (inherit) settings, StringSetting,
  ActionSetting.
- The key settings (2026-12-02, after wotr-access's): the `key_binding` control type and `controls::key_binding`
  (wotr-access's ModBinding row), `InputAction::labelled`, and `Screen::captures_all_keys` (CK3 addition: not even
  the Global keys fire while a new key is being taken).
- `GraphBuilder::first_in_stop` (CK3 addition, 2026-12-21): the first focusable node declared in a Tab-stop, for a
  screen that sends focus to the top of a page the game has just replaced (the activity planner after a place is
  picked: the navigator would land on the remembered row).
- `GraphBuilder::entry_says_row_only` and `GraphRender::entry_row_only` (CK3 addition, 2026-12-21): a landing on
  entering the screen (opening it, coming back to it) says only its row, as a move from the level just above, not
  every group above it. For a screen that opens deep in a tree (the dynasty tree opens on the player, thirty
  generations down). wotr-access says the whole path.
