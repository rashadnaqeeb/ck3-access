# CK3 Access

A screen-reader accessibility mod for Crusader Kings III, so the game can be played by a blind player through speech,
with no OCR.

Status: early, and for developers only: there is nothing to install yet. On the Mac the mod runs inside the game and
reads the whole front end, with every screen usable from the keyboard: the main menu, Settings, Game Rules, New
Game, Load Game, Host Game, Join Game, Achievements, the Encyclopedia, Credits, the Paradox account window and the
game's dialogs, with their tabs, check boxes, sliders, dropdowns, text fields and tooltips. Any window not yet
modelled is still read, plainly, in the game's own order. Nothing inside a running game has been made comfortable
yet, and so far the mod has been checked by its author's tools rather than by ear. On Windows the same mod runs
inside the game and reads the main menu, in a developer's set-up only: it does not speak there yet.

Every string the mod speaks exists in the nine languages the game ships; the translations have not been reviewed
by speakers of those languages.

The goal is a mod for both macOS and Windows.

See [CHANGES.md](CHANGES.md) for what is new in each release, once there are releases.

## Keys

These work wherever the mod has the keyboard (the main menu and the game's windows, so far).

- `Up` and `Down`: previous and next item.
- `Left` and `Right`: across a row or a table; change a slider; open and close a group.
- `Tab` and `Shift+Tab`: next and previous section of the screen.
- `Home` and `End`: first and last item of the list.
- `Ctrl+Up` and `Ctrl+Down`: previous and next group under a heading (a section of Settings or of the main menu), or
  region of a table.
- `Enter`: activate the item: press a button, flip a check box, open a dropdown's options, switch to a tab, start
  typing in a text field.
- In a text field, after `Enter`: type as usual; every key goes to the game's field, and the mod says what you
  typed, what `Backspace` or `Delete` removed, and the character under the caret after `Left`, `Right`, `Home` or
  `End`. `Enter`, `Escape` or `Tab` ends typing.
- `Backspace`: the item's second action, where it has one.
- `Space`: open the item's tooltip as a page you can arrow through. `Space` on a line of it follows that line's
  links; `Escape` goes back one page.
- `Escape`: back, or close the window.
- Letters: jump to the item whose name starts with what you type. `Up` and `Down` then move among the matches;
  `Escape` clears the search.
- While the game is starting up or going back to the main menu (the mod says "Loading" until the main menu is
  ready): `Up` or `Down` says "Loading" again.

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
