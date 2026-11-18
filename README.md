# CK3 Access

A screen-reader accessibility mod for Crusader Kings III, so the game can be played by a blind player through speech,
with no OCR.

Status: early. On the Mac, in a developer's set-up, the mod reads the main menu, Settings and Game Rules and lets you use them from the keyboard: menus, tabs, check boxes, sliders, dropdowns and tooltips. There is nothing to install yet and nothing else has been made comfortable. The project is at the stage of reading the game: a Windows
prototype in mid 2026 proved that a library loaded into the game can read on-screen text straight out of the game's
own interface objects, and development has since moved to the Mac build of the game, whose program file still
carries the real names of its functions. A research spike on the Mac has read the whole main menu, its tooltips
included, pressed its buttons and spoken through the screen reader, all from inside the game.

The mod's interface layer now exists as tested code with no game attached: the navigation model (after wotr-access
and Grimdark), controls, tables, a tooltip reader, type-ahead search, rebindable keys, and every spoken string in
the nine languages the game ships. Connecting it to the game is the next step.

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

## For developers

- [CLAUDE.md](CLAUDE.md): game facts, tools, rules and traps. Start here.
- Build and test: `cmake -S . -B build/mac -G Ninja && cmake --build build/mac --target check`.
- [docs/re_mac_binary.md](docs/re_mac_binary.md): what the Mac build of the game contains, with evidence.
- [docs/platforms.md](docs/platforms.md): how work done on the Mac is carried to Windows, and game patches.
- [src/core/README.md](src/core/README.md): the engine-free interface layer, where it came from and what changed.
- [docs/translating.md](docs/translating.md): how the mod's own words are translated.
- [third_party/README.md](third_party/README.md): code taken from other projects, and their licences.
- [docs/design-notes.md](docs/design-notes.md): design ideas carried from the exploratory phase. Nothing in it is built.
- [docs/re_windows_prototype.md](docs/re_windows_prototype.md): what the Windows prototype proved.
- [docs/prior-art.md](docs/prior-art.md): notes from the earlier CK3 OCR mod.
- [docs/devlog.md](docs/devlog.md): dated history.
