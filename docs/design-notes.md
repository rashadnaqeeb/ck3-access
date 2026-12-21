# Design notes carried from the exploratory phase

Ideas, not plans. Some has since been built (the in-game hub, the map's title-tree view: marked in their sections);
the rest is not built as a mod; research probes (`probes/`) tried the mechanisms marked
"seen live" once each in the running game on 2026-11-18 (docs/devlog.md). They come from the exploratory Windows work (2026-06 to 2026-08), the sibling
mods, and the static reading of the Mac build on 2026-11-18. The original nine planning documents, including the old
roadmap, were retired on 2026-11-18 because they were written for a stripped binary; they are in git history (the
first commit, `docs/01-architecture.md` to `docs/09-agami-notes.md`). When a piece gets built, its real mechanism doc
replaces its section here; a section that turns out wrong is deleted, not kept.

## Why this shape at all

- CK3 gives a mod no way to ask "what is on screen now". Script, .gui and data binding only render outward. A mod
  built on them must hand-author an accessible copy of every screen, which is what stalled both earlier attempts
  (docs/prior-art.md).
- Code inside the game process can walk the live widget tree, read every widget's text and activate widgets
  generically. That covers new and DLC screens with no per-screen work.
- Structured reading instead of OCR: class, name, text and tree position arrive as text, which a blind developer and
  an LLM can build and maintain end to end. OCR needs someone to look at the screen whenever a patch moves the UI.

## What the Mac build's names change

The exploratory design assumed a stripped binary: scan memory for vtable pointers, read members at disassembled
offsets, click by moving the real mouse, take keys with an OS keyboard hook. With names the engine's own functions
are in reach (docs/re_mac_binary.md), and each beats its workaround:

- Find the GUI with `PdxTools::GetGuiContext()` instead of a heap scan. Seen live.
- Read text with the widget's virtual `GetText()`, tooltips with `GetTooltip()`, and compare against the game's own
  `GetWidgetInfo(CUTF8String&)` debug description.
- Activate by delivering the engine's own event (`CPdxGuiContext::SendEvent`) or calling the button's `OnClick`, so
  sounds run and no real cursor moves. `OnClick` seen live on three buttons; it skips the disabled check, and two
  other buttons ignored it, so the event route still needs trying.
- Take keys at SDL's event filter (`SDL_SetEventFilter` can drop an event before the game sees it; SDL is the input
  layer on Windows too) rather than an OS hook. This was the exploratory phase's top unsolved risk.
- Tick from a named engine function rather than a graphics call. Seen live: no hook is needed at all on the Mac,
  because the game's event pump drains the main dispatch queue.
- Get a tooltip by sending the widget the engine's own tooltip event, with no mouse and no waiting. Seen live for
  text tooltips.

Reading stays the default. Every call into the engine is a deliberate, named, guarded choice.

## Pieces

- Loader: permanent. Injected at start. Owns every hook, every thread, the binding of names to locations
  (docs/platforms.md), the tick, a job queue with a fault guard, the speech output, and in dev builds a loopback
  server.
- Core: reloadable, where the mod lives. No hooks, no threads; entry points init, tick, command, shutdown, all on
  the game's thread. Anything it registers with the engine it removes in shutdown.
- Probes: one-shot compiled scraps run once on the game's thread through the dev server, the native stand-in for an
  eval endpoint.
- The reason for the split: the game takes many minutes to load, so a restart is the cost to design away. Grimdark
  and Hades 2 Access both work this way; their loops are the reference (`../gdaccess/tools/gd.py`,
  `../hades2/scripts/dev.sh`).
- An engine-free layer (message building, navigation graph, cursor identity, typeahead) kept apart and unit-tested,
  as Grimdark's `src/core` is.
- Hook as lightly as possible: call or read first, then replace a pointer the engine calls through (an event filter,
  a vtable slot), and patch code only as a last resort.

## UI, language and localization

Decided 2026-11-18 and recorded in `.claude/rules/ui-standard.md` and `.claude/rules/locale.md`: C++; the wotr-access UI standard through Grimdark's C++
core; every mod string localized in CK3's nine languages. What follows are the notes on fitting that standard to
this game; they are proposals until a screen is built.

- A `Screen`'s activity predicate is "this named window is visible": windows exist hidden from the start
  (`jomini_settings_window`, `game_rules`, `login_window`, ...), so it is a flag read on a widget found by name.
  The message box `jomini_message` is this game's generic modal, the counterpart of wotr-access's
  `MessageModalScreen`, on a high layer.
- A `ControlId` is the widget pointer (compared, never dereferenced later) and then a structural key: window name,
  widget name, row index.
- A node's label, state and tooltip come from the live widget each render: text through `GetText` with the markup
  cleaned at the output boundary, the tooltip through the engine's tooltip event, disabled and hidden from the flags.
  `TOOLTIP:` tags inside text become the links of wotr-access's tooltip documents.
- Activating a node presses the widget that owns the `onclick` in the .gui file, which is often an enclosing
  `button_group`, not the visible icon. The screen's author reads the .gui file; that is cheap here because every
  widget is named.
- Identity of a widget, in layers: its class (the control type), its name (Paradox names widgets semantically:
  `piety_value`, `header_text`), its text, its chain of named ancestors, then the tooltip for icons and unlabeled
  things. The fallback screen for an unmodelled window is built from these alone.
- Keys: SDL's event filter decides per event whether the game or the mod gets a key, driven by the top screen's
  input categories (wotr-access's "focus mode" lever is this filter). Typing into a game text field passes
  everything through.
- The mod's language follows the game's `language` setting (`l_english` and so on in `pdx_settings.txt`; find the
  live value in the engine). Use the game's own word wherever a mod string names something the game names.

## The map (the user's ideas, 2026-11-19; mode one built in part, below; the free cursor not built)

Two ways to step through the map, both still being thought through (the user: "needs more thought in general"):

- Hierarchy and neighbours. Zoom keys move up and down the title tree (barony, county, duchy, kingdom, empire);
  at a level, a list of neighbouring units of that level to move to. Seas and other things that do not fit the
  tree are treated the same way. A map mode could change the unit moved by (a culture's contiguous area instead of
  a kingdom). Live facts behind it: county neighbours stored by the game, higher tiers computed from them; both
  title trees walkable; sea regions nest but cover only 264 of 477 sea zones; title centres for direction and
  distance (`docs/game-facts.md`, "The map for the two navigation designs").
- A free cursor with a scanner, as in the Civilization VI mod (`../Civ-VI-Accessibility-Integration`,
  `src/UI/inGame/WorldScanner/`: categories, subcategories, groups, items; contiguous zones in
  `WorldScannerZoneUtils.PartitionPlotIndices`; its religion lens groups cities by majority religion, not by
  area). Here categories would cluster contiguous provinces sharing a value (culture, faith, realm...). The cursor
  is a point on the 9216 x 4608 province image (a typical land province is about 31 x 31 pixels, a sea zone about
  117 x 117; a 10-pixel step lands in every province); crossing a border names the border's kind (river, large
  river, strait) and what changed. Clustering the whole map by culture costs under a millisecond (346 areas).

### Mode one, the title-tree view (the user's decisions, 2026-11-21; free browsing built, `app/map_view.h`)

- Free browsing is the hub's Map stop itself (the user, 2026-11-21): Page Up and Page Down there, Escape still the
  game's menu; the game's map-mode buttons are not in it (kept for the free cursor, mode two). Built.
- Available whenever the game shows the map for picking: free browsing (the hub's Map stop becomes this view) and
  every pick the game starts, which opens the view by itself: moving an army, travel and activity destinations,
  interaction and decision targets. Escape leaves it. Built: the army move (the army window), Grant Titles and
  Revoke Title (their windows; the map a Tab-stop of each, as a pick's window closes with the pick), and the
  activity planner's destination (the map its last Tab-stop on Destination Selection).
- The de jure tree only: barony (the province, the lowest level and the closest zoom), county, duchy, kingdom,
  empire, and hegemony where one exists. Page Up goes to the de jure liege; on the highest title a place has
  (a hegemony, an empire with none above, an orphan kingdom or duchy with nothing above) Page Up says it is the
  top. Page Down goes back to the child you came up from; with nothing remembered, to the child holding your realm's
  capital if it lies inside, else the title's de jure capital child. The camera pans
  and zooms to suit the level, closest at the barony.
- One flat list per level, in sections that `Ctrl+Up` / `Ctrl+Down` jump between: the current title, then the
  action (move here, travel here, pick this: at the barony, or at the tier a title pick takes, such as the title
  selector's tier or grant/revoke's county), the titles under it, the neighbours of the same tier, and during a
  pick a section of the valid targets near you by distance. Invalid places stay in the other lists, saying so with
  the game's reason. A pick that already holds its own list (the title selector, the activity planner's
  destinations, grant and revoke title) opens on the valid-targets section, filled from that list. An army move:
  Enter orders it, `Shift+Enter` adds a waypoint, `Ctrl+Enter` moves without gathering (the game's Shift and Ctrl
  right-click).
- Each title speaks the game's own tooltip for it. Neighbours go clockwise from north, each with its direction and
  its distance in days at the real speed of what is being moved, modifiers included, as the game would give it: an
  army at 100% while browsing freely, the selected army's own speed during a move, character travel speed during
  travel. Barony to barony follows the game's border costs; above the barony, centre to centre. Onto or off the
  water the total includes boarding or landing; an impassable neighbour says so, with no days. The camera moves
  only on Enter (going to a child or neighbour), not while arrowing.
- Water: sea zones can be stood on (fleets, embarking, sea travel). From barony to duchy the neighbours list the
  sea zones themselves; from kingdom up, their sea regions. A sea zone's Page Up goes to its region; a zone with
  no region stands alone at kingdom level and above.
- Every province can be stood on, titled or not: sea zones, major rivers, lakes, wastelands and impassable ones, so
  the player can always walk across to the other side; one with no title above says so on Page Up (a sea zone goes
  to its region). Neighbours across a sea are not listed: the sea zones take their place (the user may revisit
  this). A strait is a neighbour, marked as such.
- Titles under a title: titular ones (no land) left out; the capital child first, then clockwise round the title's
  centre. Above the barony a title speaks the game's own de jure title tooltip, with the current map mode's line
  first as the lens.
- A second tree on a key (`Shift+PageUp`, the user, 2026-11-21; built): geography. The game's world regions (`map_data/geographical_regions`, `world_*`: World
  Europe > West Europe > Britannia, each leaf a list of duchies), then the duchies, counties and baronies; kingdoms
  and empires skipped. Same lists, sections and keys. Every landed county is in a world region; 114 Himalayan and
  Burmese ones are in two (Page Up there goes back the way you came, else the first). A title never has two de jure
  parents. The five regions the game leaves unnamed get the mod's own names in all nine languages (the user):
  North-West Africa, North-East Africa, the Western Sahara, the Central Sahara, Asia and India.
- The camera always glides (the game's pan; measured live, Ireland to Constantinople in about a second) and only
  ever moves the camera: the mod never sets the game's sound itself. Zoom, chosen from the map's sound (`docs/game-facts.md`,
  "The map's audio and the camera") and to be tuned by ear: barony step 0 (its own holding and two or three around
  it, loud and panned), county 4 (holdings within about two provinces), duchy 6 (the nearest holdings, faint),
  kingdom the game's own framing but no closer than 9 (sieges and battles still heard, then the terrain bed),
  empire and hegemony the game's framing but no closer than 15 and never the paper map (21 up). A sea zone as a
  county, a sea region as a kingdom. In the geography tree a leaf region (Britannia) is framed as an empire, and
  the big layers above go up onto the paper map (the user): a region of regions such as West Europe at step 25
  (the map room rising, a little wind), a continent such as World Europe at 34 (the table itself).
- Opens where it matters: the selected army's barony, the travel's start; free browsing where you last were,
  else your capital barony.

Conclusions so far: the game's map modes hold no information of their own (the colours come from getters the mod
can read); keep the game's current mode as a lens, since the province tooltip follows it, and let the mod supply
the overview a picture gives. Armies must be filtered by the fog of war (on 2026-11-19 all 19 were hidden from the
player). The text engine reaches script content, so no companion script mod is needed for anything found so far
(it would risk the checksum and conflict with other mods). Roads exist without Silk and Silver (the 125 historical
roads start at tier 1); speak a road only at tier 1 or above. The game's own map keys can be given to it on purpose
(`keys::give_shortcut`, the game's shortcut table called directly; LIVE 2026-11-20 for map modes, pause and zoom);
the camera is panned by the game's own `PanCameraTo` (`game/map.h`).

## The in-game hub (the user's decisions, 2026-11-20; built, `app/hub.cpp` and the mod's own screens)

The research behind it: `docs/game-facts.md`, "The in-game main screen". Built as one piece and tested together
(the parts depend on each other too much to test one alone by ear).

The hub (the main game screen, replacing the fallback there), four Tab-stops in this order:

- **Character**: the ruler first (name and age, primary title, faith, culture, house, legitimacy, lifestyle,
  stress, inventory, whatever the government adds), then the resources the game shows (gold, prestige, piety,
  renown, soldiers, domain, and the government's own: treasury, provisions, herd, influence...), each read from
  the game ("Gold: 122, +1.9"), never a fixed list.
- **Map**: the map's title-tree view ("Mode one" above); the map modes were dropped from it (the user, 2026-11-21).
- **In progress**: wars with war score, schemes, raids, holy wars, activity or travel, situations, struggles,
  epidemics and the rest, one row each, Enter opens it. A row saying so when there is nothing.
- **Screens**: the mod's notification screens first, each with its counts, as a reminder to check them; then the
  game's windows with their game keys (read from the game): F1 to F10, Situations, Royal Court, Government,
  Outliner, Constructions, Activities, Wars (left out when built: the game has no list of wars), Faith, Culture,
  Domicile, Ledger, Encyclopedia, Find Character, Find Title, Message Settings.
- Coming back to the hub (a window closed, a game loaded) says the focused row only (changed by the user, 2026-11-20:
  the date and speed were dropped; Shift+T says them).

The mod's own screens, opened from anywhere (over any window and over events), closing back to where the player was:

- **Ctrl+A, Alerts**: three groups, Offers (they expire; days left), Alerts, Tips (the game's own sub-groups as
  tree nodes), regions for Ctrl+Up / Ctrl+Down, Alerts and Tips with Dismiss All (not Offers: it
  would turn them all down; the user, 2026-12-07). Enter does the game's click; Delete dismisses (the game's
  right-click).
- **Ctrl+M, Messages** (the feed): newest first; a row says title, description, date; Delete dismisses; Dismiss All.
- **Ctrl+R, Resources**: the same resource rows as the Character stop.
- **Ctrl+W, In progress**: the same rows as the In progress stop.

Time, from anywhere: **Shift+Space** pause, **Shift+1 to Shift+5** speed, **Shift+T** reads the date then the speed.

Keys: Ctrl is Ctrl on the Mac too. Command stands in for Ctrl ONLY with the arrow keys (Mission Control), or Ctrl+Q
would be Cmd+Q (built so: `keys.cpp`, `mods_of`). No bare letters (type-ahead).
The game's map-mode Ctrl keys may be taken over.

Messages, the same everywhere:

- **Links**: a message, toast, popup, alert or event is about a character, a title, a list of people... Enter opens
  its link, or a list of its links when it has several (the left and right character, title, house, artifact,
  faith of a `PlayerMessageItem`, and the links in its text).
- **Toasts**: on arrival the toast opens at once as the mod's popup, the game told to hold it
  (`StartDelayingMessage`); closing it MUST run the game's dismiss (`DismissMessage`), which brings the next queued
  toast into the same popup.
- **Message popups** (the game's `window_message_popup`): take focus as a game window, modelled to read cleanly.
- **Announced unprompted**: a new feed message and a new alert or offer, as kind and title ("Message: Heir Born",
  "Offer: Marriage proposal").
- **Events**: the number keys move the mod's cursor to that option (as in wotr), never pick it; Shift+numbers stay
  the speed keys.

Added on the second pass (the user, 2026-11-20):

- **The game's own window keys**: those that are not bare letters pass through to the game as the game has them
  (F1 to F10, Shift+F1, Shift+F2, Alt+F1, Alt+R, Alt+T, Alt+A, Alt+W, Alt+D). Those that are bare letters get Ctrl
  versions (Ctrl+C find character, Ctrl+V find title, Ctrl+Q outliner, and the same for message settings,
  situations, constructions); the screens list shows whichever key actually works. The 40 unlabelled buttons beside
  the date are invisible holders of shortcuts (faith, culture, ledger, capital, message settings, map modes): never
  rows, but a list of the game's shortcuts.
- **While typing** in a game text field: Shift+T, Shift+1 to Shift+5 and Shift+Space type; Ctrl+A/M/R/W still open
  the mod's screens; Ctrl+C and Ctrl+V copy and paste; toasts still open at once.
- **Outside a game** the in-game keys do nothing.
- **Shift+T** says why the game is paused when it is (by the player, or by an event: `IsManuallyPaused`,
  `IsPausedByEvent`).
- **Also in this piece**: achievement popups announced; the ruler objective (a top-bar button) in the Character
  stop; events modelled (the number keys move to an option, Enter opens links); the tutorial and advice windows the
  Advice alerts open.
- **An in-game walk**: `walk.py` loads a fixed test save kept on this machine, opens the hub, the Ctrl screens and a
  few windows, and compares the readings, so later changes cannot silently break the in-game screens.
- **Merged messages** (the user, 2026-11-20, after research): the game rewrites the one entry ("You, Ulf and 2
  others ..."); the row reads what the game shows, and a merge is announced like a new message.

What must be built underneath: a screen the mod opens and closes, above the game's windows; global keys (the
`Global` input category, working during text entry too); right-click through the game's own handler; reading a
tooltipwidget (resources, several in-progress items); the toast hold.
