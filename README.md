# CK3 Access

A screen-reader accessibility mod for Crusader Kings III, so the game can be played by a blind player through speech,
with no OCR.

Status: not playable. There is nothing to install yet. The project is at the stage of reading the game: a Windows
prototype in mid 2026 proved that a library loaded into the game can read on-screen text straight out of the game's
own interface objects, and development has since moved to the Mac build of the game, whose program file still
carries the real names of its functions. A research spike on the Mac has read the whole main menu, its tooltips
included, pressed its buttons and spoken through the screen reader, all from inside the game.

The mod's interface layer now exists as tested code with no game attached: the navigation model (after wotr-access
and Grimdark), controls, tables, a tooltip reader, type-ahead search, rebindable keys, and every spoken string in
the nine languages the game ships. Connecting it to the game is the next step.

The goal is a mod for both macOS and Windows.

See [CHANGES.md](CHANGES.md) for what is new in each release, once there are releases.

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
