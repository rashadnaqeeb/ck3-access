# CK3 Access

A screen-reader accessibility mod for Crusader Kings III, so the game can be played by a blind player through speech,
with no OCR.

Status: early, and for developers only: there is nothing to install yet. On the Mac the mod runs inside the game and
reads the whole front end, with every screen usable from the keyboard: the main menu, Settings, Game Rules, New
Game, Load Game, Host Game, Join Game, Achievements, the Encyclopedia, Credits, the Paradox account window and the
game's dialogs, with their tabs, check boxes, sliders, dropdowns, text fields and tooltips. Any window not yet
modelled is still read, plainly, in the game's own order. In a running game your ruler, the map, armies, the character
window, events, alerts and messages have screens of their own; most other windows are read plainly. Windows does the
same as the Mac and speaks through your screen reader (checked with NVDA), in a developer's set-up only.

Every string the mod speaks exists in the nine languages the game ships; the translations have not been reviewed
by speakers of those languages.

The goal is a mod for both macOS and Windows.

See [CHANGES.md](CHANGES.md) for what is new in each release, once there are releases.

## The launcher

CK3 Access has its own launcher, used in place of Paradox's: it picks the playset, the DLC and the mods, and starts
the game with the mod in it. For now both are a developer's build. On the Mac it is `CK3 Access.app` in
`~/Library/Application Support/CK3Access/dev`; the first time it opens, macOS may ask whether it may use your
Documents folder, where the game keeps its settings and mods: allow it. On Windows it is `CK3Access.exe` in
`%LOCALAPPDATA%\CK3Access\dev`. Steam must be running.

The main window is a column: the game and its version, then `Playset`, `DLC`, `Mods` and `Play`.

- `Up` and `Down`, or `Tab` and `Shift+Tab`: move through the column. `Home` and `End` (on a Mac, also
  `Cmd+Up` and `Cmd+Down`): its first and last item.
- `Enter` or `Space`: press the button. `Playset` opens the list of playsets, `DLC` and `Mods` the two lists
  below, and `Play` starts the game with the playset shown.

In the DLC and Mods windows there are two lists, the active one first.

- `Tab` and `Shift+Tab`: from one list to the other.
- `Enter` or `Space`: move the item to the other list. You stay in the same list, on the item that took its place.
  A mod you switch on goes to the bottom of the active list.
- The active mods are in load order: a mod lower in the list loads later, and wins where two mods change the
  same thing. `Shift+Up` and `Shift+Down` move the mod one place, `Shift+Home` and `Shift+End` (on a Mac, also
  `Shift+Cmd+Up` and `Shift+Cmd+Down`) to the top or the bottom; its new place is read out.
- After a mod's name: "made for the current version", or the version it was made for when that is another one
  ("made for version 1.19.*"); nothing when the mod does not say. A mod in the playset that is no longer installed
  says "not installed", and is left out when the game starts.
- `Escape`: back to the main window. Every change is kept at once.
- Letters: jump to the item whose name starts with them, as in any list.

In the Playsets window:

- `Enter` or `Space` on a playset: use it, and go back to the main window.
- `Tab` to `New playset`, `Rename playset` and `Delete playset`. A new playset starts with every DLC on and no
  mods.
- `Escape`: back to the main window. (In the main window `Escape` does nothing; close it as any window, or quit with
  `Cmd+Q` on a Mac.)

The first time, the launcher's playset is what Paradox's launcher last started the game with. Paradox's launcher
keeps working beside it: each launcher sets up the game's mod files when you press Play in it. The file
Paradox's launcher had written is kept, the first time, in the game's folder in Documents, as
`ck3access/dlc_load.before.json`; the launcher's own playsets are `ck3access/playsets.json` there.

## Keys

These work wherever the mod has the keyboard (the main menu and the game's windows, so far).

- `Up` and `Down`: previous and next item.
- `Left` and `Right`: across a row or a table; change a slider; open and close a group.
- `Tab` and `Shift+Tab`: next and previous section of the screen.
- `Home` and `End`: first and last item of the list.
- `Ctrl+Up` and `Ctrl+Down` (`Cmd+Up` and `Cmd+Down` on a Mac): previous and next group under a heading (a section
  of Settings or of the main menu), or region of a table.
- In a table (a list of characters): `Up` and `Down` go through the rows, and down the first column each row is read
  whole; `Left` and `Right` go through its columns. `Up` from the first row reaches the column headings: `Enter` on
  one sorts by it, and again for the other order. Typing a name jumps among the rows only. Where each character has
  a button of their own (Assign, among a council seat's candidates), it is the last column: `Enter` presses it.
- `Enter`: activate the item: press a button, flip a check box, open a dropdown's options, switch to a tab, start
  typing in a text field.
- In a text field, after `Enter`: type as usual; every key goes to the game's field. What you type is left to your
  screen reader to echo; the mod says the character `Backspace` or `Delete` removed, anything pasted, and the
  character under the caret after `Left`, `Right`, `Home` or `End`. `Enter`, `Escape` or `Tab` ends typing.
- `Backspace` or `Delete`: the item's second action, where it has one: the game's right-click (in a game it
  dismisses an alert, a tip or a message).
- `Space`: open the item's tooltip as a page you can arrow through. `Space` on a line of it follows that line's
  links; `Escape` goes back one page.
- `Escape`: back, or close the window.
- `F12`: the mod's settings, from anywhere (it takes the game's screenshot key). The tabs come first, then the
  selected tab's settings, then Reset for that tab and Reset all. In a map, `F12` opens the Map tab at that map's
  items. `F12` or `Escape` closes them.
  - Input: every key of the mod, in sections (General, Menus, Map). `Enter` on a command takes the next key you
    press as its key (`Escape` cancels); `Backspace` adds another key or clears them. A key another command of the
    same kind had is taken from it, and that is said. Reset Input puts every key back.
  - Map: for the main map, the army window, Grant Titles and Revoke Title, what a place says after its name and in
    what order. `Enter` turns an item on or off; `Shift+Up` and `Shift+Down` move it. A place leaves out an item it
    has not (a kingdom has no garrison).
  - UI: whether every control says its role ("button") and its position ("2 of 6").
  - They are kept in your own folder, not the mod's, so updating the mod keeps them: on the Mac
    `~/Library/Application Support/CK3Access/settings.json`, on Windows `%APPDATA%\CK3Access\settings.json`. A
    file the mod cannot read is kept beside it as `settings.bad.json` and the defaults are used.
- Letters: jump to the item whose name starts with them, as in any list.

In the Playsets window:

- `Enter` or `Space` on a playset: use it, and go back to the main window.
- `Tab` to `New playset`, `Rename playset` and `Delete playset`. A new playset starts with every DLC on and no
  mods.
- `Escape`: back to the main window. (In the main window `Escape` does nothing; close it as any window, or quit with
  `Cmd+Q` on a Mac.)

The first time, the launcher's playset is what Paradox's launcher last started the game with. Paradox's launcher
keeps working beside it: each launcher sets up the game's mod files when you press Play in it. The file
Paradox's launcher had written is kept, the first time, in the game's folder in Documents, as
`ck3access/dlc_load.before.json`; the launcher's own playsets are `ck3access/playsets.json` there.

## Keys

These work wherever the mod has the keyboard (the main menu and the game's windows, so far).

- `Up` and `Down`: previous and next item.
- `Left` and `Right`: across a row or a table; change a slider; open and close a group.
- `Tab` and `Shift+Tab`: next and previous section of the screen.
- `Home` and `End`: first and last item of the list.
- `Ctrl+Up` and `Ctrl+Down` (`Cmd+Up` and `Cmd+Down` on a Mac): previous and next group under a heading (a section
  of Settings or of the main menu), or region of a table.
- In a table (a list of characters): `Up` and `Down` go through the rows, and down the first column each row is read
  whole; `Left` and `Right` go through its columns. `Up` from the first row reaches the column headings: `Enter` on
  one sorts by it, and again for the other order. Typing a name jumps among the rows only. Where each character has
  a button of their own (Assign, among a council seat's candidates), it is the last column: `Enter` presses it.
- `Enter`: activate the item: press a button, flip a check box, open a dropdown's options, switch to a tab, start
  typing in a text field.
- In a text field, after `Enter`: type as usual; every key goes to the game's field. What you type is left to your
  screen reader to echo; the mod says the character `Backspace` or `Delete` removed, anything pasted, and the
  character under the caret after `Left`, `Right`, `Home` or `End`. `Enter`, `Escape` or `Tab` ends typing.
- `Backspace` or `Delete`: the item's second action, where it has one: the game's right-click (in a game it
  dismisses an alert, a tip or a message).
- `Space`: open the item's tooltip as a page you can arrow through. `Space` on a line of it follows that line's
  links; `Escape` goes back one page.
- `Escape`: back, or close the window.
- `F12`: the mod's settings, from anywhere (it takes the game's screenshot key). In a map it opens that map's own
  settings: what a place says after its name, and in what order, kept separately for the main map, the army window,
  Grant Titles and Revoke Title. `Enter` turns an item on or off; `Shift+Up` and `Shift+Down` move it. A place
  leaves out an item it has not (a kingdom has no garrison). `F12` or `Escape` closes them.
- Letters: jump to the item whose name starts with what you type. `Up` and `Down` then move among the matches;
  `Escape` clears the search.
- While the game is starting up or going back to the main menu (the mod says "Loading" until the main menu is
  ready): `Up` or `Down` says "Loading" again.

`Ctrl` is `Ctrl` on a Mac too; only with the arrows does `Cmd` count as `Ctrl` (`Cmd+Up`, `Cmd+Down`).

### In a game

The main game screen has four sections, `Tab` between them:

- Character: your ruler (name and age; `Enter` opens the character), faith, culture, house, realm, legitimacy,
  lifestyle, inventory, stress, your objective when you have one, then each resource the game shows you (gold with
  its monthly change, prestige, piety, renown, soldiers, domain, and whatever your government adds). The tooltip of
  each is read after it; `Space` opens it as a page.
- Map: the map as places within places, from a barony up through its county, duchy, kingdom and empire. It starts
  at your capital, then stays where you left it. First the place you are on, then what it contains ("Contains"),
  then its neighbours of the same kind, clockwise from north. Each place says its name, its holder, a barony's
  or county's culture and faith (and its garrison while you move an army), then its direction, the days an army takes to get there and the river or strait on the way. Sea zones, rivers and wastelands are places too, so you can always walk
  across, and the seas they make up (the Irish Sea, the Atlantic Ocean) are places above the sea zones, bordering
  kingdoms and empires. `Ctrl+Up` and `Ctrl+Down` jump between those three parts. Each place's own tooltip is read after it;
  `Space` opens it as a page.
  - `Enter` on a place under this one, or beside it, goes there. The camera follows.
  - `Enter` on the place you are on opens its title's window (a barony's, a county's, a kingdom's).
  - In a place's tooltip page (`Space`), `Enter` on the holder's line opens his character window; `Space` there
    follows his tooltip.
  - `PageUp`: up to the place this one is part of (a barony's county, a county's duchy, a sea zone's sea).
  - `PageDown`: back down to the place you came up from, else the one holding your capital, else its capital.
  - `Shift+S`: back to your capital.
  - `Shift+PageUp`: up the geography tree instead: a duchy, kingdom or empire goes to the part of the world it is in
    (Britannia), and on up through Western Europe to Europe. Below the duchy it is the same as `PageUp`.
  - `Shift+PageDown`: the same as `PageDown`.
- In progress: your wars, schemes, raids, situations and the rest, one item each; `Enter` opens it.
- Screens: the mod's screens with how many things are in each, then the game's windows with their keys; `Enter`
  opens one.

The army window (an army selected, for instance with Raise All Armies in the Military window, `F3`) opens on the
map, with the same keys, at the barony the army stands in, the days counted at the army's own speed; the window's own
rows are the section before it (`Tab`).
Each barony and sea zone there has "March here" after its name, with the game's own forecast (the days to arrive,
the advantage, supply, boarding). `Enter` on it orders the army there; `Shift+Enter` adds it as a waypoint after its
path; `Ctrl+Enter` sends the armies without waiting for each other. `Escape` closes the window, which also
deselects the army, as in the game.

Grant Titles and Revoke Title (from a character's interactions) have the map as their last section too, opening at
your capital. A county and its baronies there have a row with the game's own word on the title: "You can grant the
Earldom of Ennis", "You are granting it", or why not. `Enter` on that row selects the title, as clicking it on the
map does; to take a title back out, use the window's own list. The section "In the list" at the end lists the
window's titles; `Enter` on one goes there.

Coming back to the main screen from a window says where you are on it; `Shift+T` says the date.

These work anywhere in a game, over any window.

- `Ctrl+A`: Alerts. Offers first (proposals and replies, with the days left before they expire), then the alerts
  (an heir unmarried, advice), then the tips; `Ctrl+Up` and `Ctrl+Down` jump between the three. A tip that stands
  for several opens with `Right`. `Enter` does what clicking it does; `Delete` dismisses it, which rejects
  an offer. The alerts and the tips each end with Dismiss all; the offers do not.
- `Ctrl+M`: Messages, newest first: title, description and date. `Enter` opens the character or title the message
  is about, or a list of them when there are several; `Space` opens its tooltip and the linked words in it (a
  message that stands for several says "and 2 others": that link lists them); `Delete` dismisses it; the list ends
  with Dismiss all.
- `Ctrl+R`: your resources, as a list of their own. `Ctrl+W`: what is in progress.
- `Escape`, or the same key again, closes these and goes back to where you were.
- A toast (the game's short notices) opens at once as a pop-up over everything and stays until you dismiss it:
  its title, its description, who or what it is about (`Enter` opens it), Message Settings and Dismiss. `Escape`
  dismisses it; the next one, if any, comes into the same pop-up.
- New messages, alerts and offers are announced as they arrive ("Message: ...", "Alert: ...", "Offer: ..."), and so
  is an achievement you earn.
- A message the game shows as a pop-up window is read as its description, its date, who it is about, then
  Confirm, Message Settings and Close.
- In Alerts, Resources and In progress, `Enter` on something that opens one of the game's windows closes the mod's
  screen, so you are in that window.
- Events: the text first (the people in it are items: `Enter` opens one), then the options. `1` to `9` move to that
  option without picking it; `Enter` picks. (The game's own `Shift+1` and so on are the speed keys here.)

- `Shift+Space`: pause or unpause.
- `Shift+1` to `Shift+5`: game speed, slowest to fastest.
- `Shift+T`: the date and the speed, and whether the game is paused (by you, or by an event, which it names).
- The game's own keys for its windows that are not letters work as in the game: `F1` your character, `F2` realm,
  `F3` military, `F4` council, `F5` trade, `F6` court, `F7` intrigue, `F8` factions, `F9` decisions, `F10`
  encyclopedia, `Shift+F1` ledger, `Shift+F2` royal court, `Alt+R` faith, `Ctrl+Alt+R` personal beliefs, `Alt+T` culture,
  `Alt+D` domicile, `Alt+A` the activity you are in, and the rest of the game's `Alt` keys. The activities to host or
  join, and an administrative or republican government, have no key: open them from the hub's Screens.
- `Enter` on a line of text with a clickable name in it (a memory) opens what clicking the name opens; with several
  names, pick one from a list.
- In the character window (`F1`): `Tab` moves between the character, the realm, the tabs and the window's buttons.
  On a person, `Enter` opens their character, `Backspace` their interactions, `Space` their tooltip. In the
  interactions, `Enter` on "2 more..." shows the rest of that group under it; `Tab` reaches pin and go to location. `Right` opens
  the traits, titles, claims, modifiers and diplomacy; where the window shows only some ("+2" beside the modifiers, more than
  eight titles or claims, diplomacy always), opening the group shows the game's full list of them, and leaving its section with `Tab`
  closes it again. Memories and View Kills (in the window's buttons) open as the window's last section; `Escape` there closes it.
  A list's Toggle Filters opens the filters as a dialog: `Escape` or its
  Close closes it.
- In the dynasty tree (the House window's Dynasty tab, Open Dynasty Tree): each person's children are under them;
  `Right` shows them and `Left` hides them, `Enter` opens the person's character. It opens on you.
- The game's letter keys for windows, with `Ctrl` (letters alone search the list you are in): `Ctrl+C` find a
  character, `Ctrl+V` find a title, `Ctrl+Q` the outliner, `Ctrl+Shift+M` message settings, `Ctrl+0` situations,
  `Ctrl+Comma` constructions.
- In a text field, `Shift` with a letter or a number types as usual.

## For developers

- [CLAUDE.md](CLAUDE.md): how to build and check, the rules every change keeps, and where everything else is.
  Start here.
- [docs/status.md](docs/status.md): what works today and what nobody has checked yet.
- `.claude/rules/`: the rules for each part of the code (the game binding, the loader, screens, the UI standard,
  the core, keys, the mod's words, Windows, the tools).
- `.claude/skills/`: the procedures: driving the running game (`dev-loop`), modelling a screen, carrying the mod
  across a game patch, reading the game's binaries.
- [docs/game-facts.md](docs/game-facts.md): what is known about the game's insides.
- Build and test: `cmake -S . -B build/mac -G Ninja && cmake --build build/mac --target check`; everything:
  `tools/check.sh`.
- [docs/re_mac_binary.md](docs/re_mac_binary.md): what the Mac build of the game contains, with evidence.
- [docs/platforms.md](docs/platforms.md): how work done on the Mac is carried to Windows, and game patches.
- [src/core/README.md](src/core/README.md): the engine-free interface layer, where it came from and what changed.
- [docs/translating.md](docs/translating.md): how the mod's own words are translated.
- [third_party/README.md](third_party/README.md): code taken from other projects, and their licences.
- [docs/design-notes.md](docs/design-notes.md): design ideas carried from the exploratory phase. Nothing in it is built.
- [docs/re_windows_prototype.md](docs/re_windows_prototype.md): what the Windows prototype proved.
- [docs/prior-art.md](docs/prior-art.md): notes from the earlier CK3 OCR mod.
- [docs/devlog.md](docs/devlog.md): dated history.
