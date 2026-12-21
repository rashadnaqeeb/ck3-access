# Where things stand (2026-12-21)

What works, what is modelled and what has not been driven yet. Keep this current: a change that makes a line here
false updates it in the same commit. Dated history is in `docs/devlog.md`; this file is only the present.

## The game build

- **The Mac verifies 1.21.2** (Steam build 27406151, since 2026-12-20: the static checks, then both walks), and the
  four builds before it. **Windows verifies 1.21.2** too (since 2026-12-20: `win_rows.py`, the front-end walk in
  the VM, and `core rowcheck` at the main menu and in the walk save; the in-game walk was not run there).

## What works

- **The mod runs in the game and reads the main menu.** Loader, reloadable core, speech, the game's language, key
  ownership, the navigation graph, the tooltip reader and activation all work together in the live game.
- Modelled: the main menu (`src/app/main_menu.cpp`), Settings (`src/app/settings.cpp`: tabs, then every
  setting of the page in one flat list, one row each with its name, kind, value and tooltip), Game Rules with its
  Save Preset window (`src/app/game_rules.cpp`: all 86 rules from the game's data), the game's small dialogs
  (`src/app/dialogs.cpp`), Load Game (`src/app/load_game.cpp`), New Game with its tutorial prompt
  (`src/app/new_game.cpp`), the DLC List (`src/app/dlc_list.cpp`), Achievements (`src/app/achievements.cpp`), the
  Encyclopedia (`src/app/encyclopedia.cpp`), Credits (`src/app/credits.cpp`), the Paradox Account window
  (`src/app/account.cpp`; only its logged-in pages seen), Host Game (`src/app/host_game.cpp`; never hosted), Join
  Game (`src/app/join_game.cpp`: the first real table, `core/graph_sheet.h`; never joined), the loading screen
  (`src/app/loading.cpp`: "Loading", then the tip; seen live for a new game and for a save loading, and checked
  against a picture), and in a game the in-game menu (`src/app/pause_menu.cpp`) with Save Game and the in-game
  Load Game (`src/app/load_game.cpp`), Exit Game (`src/app/dialogs.cpp`) and the character selection behind
  Switch Character (`src/app/lobby.cpp`; its Landless Rulers list reads only the rows the game has built, about
  seven of 835, and a character on the map cannot be picked yet), all driven live 2026-11-20; and the front end
  being built, at start-up and on leaving a game ("Loading" until the main
  menu is there). New Game, Load Game, Join Game and Host Game name their Tab-stops (sections; the rule is in
  `.claude/rules/screens.md`). Text fields can be
  typed into (`src/app/text_entry.h`).
- Everything else gets the honest fallback (`src/app/surface_screen.h`): each of the game's windows is its own
  screen listing every control and text in the game's order; everything else on screen is one screen with a
  Tab-stop per panel. Read by it now, seen live: the Outliner, Constructions, Situations, Factions, the Character
  Finder (Game Rules and the in-game HUD were too, before they were modelled).
- Check boxes, sliders and dropdowns work in every screen, the fallback included; the game's lists are scrolled to
  follow focus.
- The mod waits for things in the game, never for a time (CLAUDE.md): a screen's part shown, the front end's list
  of saves read (`game/frontend.h`), a frame of the game's run.
- Known rough edges of the fallback: a control whose label is a separate text is "unlabelled", a window with no
  title text has no name, and a long list shows only the rows the game has built (`docs/game-facts.md`, "A grid
  builds widgets only for what is in view").
- Tooltips: a row's tooltip is read after the row when focus lands on it (last, after the position); Space opens
  it in the reader, where the linked words on a line can be followed, to any depth, Escape stepping back. Seen
  live for game concepts, a government type and a character (a place's holder, followed from its tooltip page in a
  game, 2026-11-22); the other tag kinds (titles, faiths...) are untested.
- **DLC and other mods.** Checked with every DLC on (23) and every DLC off on the main menu's screens: all read by
  their own models. One Workshop mod tried on the menus (VIET Events: six more game rules, two more concepts, every
  screen still on its own model). NOT CHECKED: a mod that changes the interface's own files, and anything in-game.
  The rule this follows is in `.claude/rules/screens.md`.
- **A mod's small change to a window costs a row, not the window** (2026-12-01): a part a modelled screen looks for
  and does not find loses only its row, unless it is essential (then the window goes to the fallback, as before);
  every control a model did not read is read in a last stop, "Other" (the sweep). Replayed against the snapshots
  with a renamed, a removed and an added widget (`mod:` cases in `tools/replay_cases.json`: the character window,
  the main menu, an event); no real interface mod tried. Whether a game is being played is the engine's answer. Every modelled window that is one of the game's views (the
  front end's views, the character, army, interaction, title-pick, menu, save, load, exit, tutorial, memories and
  pop-up windows; and since 2026-12-01 Settings, Game Rules, the Encyclopedia, Achievements, Join Game, the lobby,
  the account window, the toast and every event window, the game's own lists of open events included, so an event
  window of a kind the mod has no name for, a mod's own, is read by the events' model; since 2026-12-02 the small
  dialogs, from the same pop-up handler's list, so a dialog of a kind dialogs.gui does not name, the dynasty perk's
  confirmation, is read as a dialog) is found by that view, not by
  its name (Mac; walked front end and in game 2026-12-01; replayed
  with the character window and the main menu renamed: each still read by its own model). The hub
  sweeps the bottom and top bars too: in the game as it ships that reads one button the hub had missed,
  Constructions, in "Other". The sweep costs about 0.05 ms a frame on average in the character window's Courtiers
  (273 rows: 0.56 ms without it, 0.61 with; `core sweep off|on`), less elsewhere. The front end's "being built"
  is told by its views too.
- **The launcher** (`src/launcher/`; `CK3 Access.app` on the Mac, `CK3Access.exe` on Windows): playsets, DLC and
  mods in native lists, Play writes `dlc_load.json` and the Workshop mods' descriptors and starts the game with the
  loader (Mac: `DYLD_INSERT_LIBRARIES`; Windows: loaded into the suspended game, the game's folder untouched). Its
  model is unit-tested on both platforms, each app is driven through every window by
  `tools/launcher_selftest.py [--win]` (by hand, after a launcher change), and a real Play was checked in the
  running game on both (mods mounted in playset order, the last winning; a Workshop mod from its folder; a DLC
  left out; the mod in the game). Used by the user with NVDA on Windows and with their screen reader on the Mac.
  NOT TRIED: starting it from Steam's launch options; a mod packed as an archive;
  a release's install folder (both apps look for the loader beside themselves).
- In a game (Mac, 2026-11-20; docs/design-notes.md, "The in-game hub"): the hub (Character with the ruler and the
  resources, Map, In progress, Screens), Ctrl+A Alerts, Ctrl+M Messages, Ctrl+R, Ctrl+W, the time keys, the Ctrl
  window keys and the game's F and Alt keys, toasts as a held pop-up, message pop-ups, events (number keys), the
  tutorial window, announcements of new messages, alerts and offers. The mod's own screens play the game's window
  open and close sounds (`game/audio.h`). Memories (`memories.cpp`). Driven in one save; `walk.py ingame` reads it.
  A character event (the game's test event `debug.0002`, its number keys) seen 2026-11-21.
  NOT SEEN: a war, a raid or a situation in progress, a full-screen event, an alert arriving, the
  ruler objective, an achievement pop-up (off in debug mode), typing in a field with the in-game keys.
- The map's title-tree view, free browsing (Mac, 2026-11-21, `app/map_view.h`, `core/map_tree.h`, `game/map.h`): the
  hub's Map stop is where you stand, the places under it and its neighbours (direction, an army's days at 100%, the
  river or strait), Page Up and Page Down through the de jure tree, Enter to go, the camera gliding and zooming by
  level; sea zones, rivers, lakes and wastelands as places; the sea regions above the sea zones, bordering kingdoms
  and empires; the geography tree on `Shift+PageUp` (world regions up to the continents). The army window has the
  map as its last Tab-stop, opening at the army's barony, with March here (Enter, Shift+Enter a waypoint, Ctrl+Enter
  without gathering: the game's right-click order); there the neighbours' days are at the army's own speed. The window's own rows are read down its tree (TreeReader, 2026-12-20: the commander as a person, "Monthly Attrition: 0%", "Supplies: 180/180", "Commander Advantage: 19"; NOT SEEN: its regiments once gathered). Grant Titles and Revoke Title (their rows read down the tree by TreeReader since 2026-12-20) have the map as their last
  Tab-stop: the pick's row at a county and its baronies (the window's own GetProvinceTooltip, Enter its SelectTitle,
  as the map's click), and "In the list", the window's titles (`game.grant_titles`, `game.revoke_title`). Driven from Luimneach up to Britannia, onto Meath and
  Galway Bay and up its sea regions; `walk.py ingame` reads it (`game.hub`, `game.map_county`, `game.map_world`, `game.map_sea`, `game.army_window`). NOT SEEN: a hegemony, a wasteland stood
  on, a title whose de jure chain was changed in play. A place's row leads with its holder; Enter on the place you
  stand on opens its title's view; Shift+S goes to the capital (2026-11-22, driven live).
- **The mod settings** (F12; `app/mod_settings.h`, rebuilt after wotr-access's 2026-12-01): every setting declared
  once in a tree (`core/settings.h`, a port of wotr's Settings: Bool, Int, Choice, categories, the map layouts),
  saved as a flat versioned file in the player's own folder (`platform::user_folder`), a file it cannot read or of
  another version set aside, never overwritten. The screen is one of its own over everything (open until closed),
  tabs as "Categories", Map (each map context's layout: ten items, on or off, Shift+Up and Shift+Down to move; F12
  in a map opens there) and UI (role and position). Driven live at the main menu 2026-12-01: toggling, moving,
  both tabs, Reset Map, F12 closing, a broken file and an old one set aside. The Input tab (wotr-access's
  bindings): every action labelled in nine languages, in sections and groups, Enter takes a new key
  (`KeyCapture`, which no other key gets past: `Screen::captures_all_keys`), Backspace adds or clears, a key of the
  same category taken from its action and said; saved as each action's chords. Driven live at the main menu: a
  rebind, a key taken from another action, clearing, F12 taken as a key, Escape cancelling, Reset all; the saved
  keys applied after a reload.
- Lists of characters as tables (Mac, 2026-11-20, `app/character_table`): in any window, modelled or not, every
  character of the list from the game's data, sortable from the headings, type-ahead by name, the game's list
  scrolled to follow, the filter window as a dialog. Driven in Arrange Marriage and the character window's Courtiers
  and Subjects.
- The character window (Mac, 2026-11-20, `app/character_window.cpp`): four stops (character, realm, tabs, actions);
  driven for the player's ruler and a courtier (Dúnacán), Family, Courtiers and Subjects; `walk.py ingame` reads it.
  Relationships driven with friends, rivals and a lover made through the console (probe `queue`), and Show all.
  NOT SEEN: a liege, a religious superior, an imprisoned or hostage character, more than 7 children or siblings,
  the game's own expanded panels (traits, titles), a clergy
  ruler's Subordinates tab.
- The character interaction menu (Mac, 2026-11-20, `app/interaction_menu.cpp`): driven for the player, the heir, a
  vassal (from the Subjects table) and a foreign child (from Arrange Marriage); "N more..." and "More..." open the
  rest under them.
- The interaction's own window (Mac, 2026-12-20, `app/interaction_window.cpp`; CInteractionConfirmationWindow):
  its column in order, content first and the answer and its button last; the effects under "Effects on X", their
  tabs, check boxes and round options, the people apart with their captions, the list to pick someone from (landed
  on, then left for the effects once someone is picked). Driven: Send Gift, Sway (a scheme), Educate Child (people
  and the list), Imprison (tabs, a check box), Set Relationship (twenty round options, one chosen). `walk.py ingame`
  reads three. NOT SEEN: an option changing the answer (the new answer is said), a cost, a title, artifact or
  men-at-arms picker inside it; the window's own list of people is read as rows, not as a table (it is a vbox).
- The decisions (Mac, 2026-12-20, `app/decisions.cpp`; CDecisionsView, CDecisionDetailView): the tabs, every
  decision of every group (the game's lists built whole, `game::build_whole`) under its group's name as a context
  and region, the great projects under their headings; a decision's window: description, Effects and
  Requirements (each line said met or not), its choice when it has one, the buttons. Driven: the list, Take
  Confession's window, the Great Projects tab; `walk.py ingame` reads all three. NOT SEEN: a decision with a choice
  (options, a character, a holy site, a title on the map), a second step (Next and Back), the assembly's approval,
  a folded group, the great project windows.
- The lifestyle window (Mac, 2026-12-20, `app/lifestyle.cpp`; CCharacterLifestyleWindow): Choose Lifestyle (a row
  a lifestyle, its name first), and one lifestyle's page: its tabs (the open one "selected"), the description, perks
  to spend and experience, the focuses under "Lifestyle Focus", each perk tree a stop under its name with its perks
  in the picture's order (by their screen positions), taken ones "unlocked"; the skills by name. Driven for the walk
  save's ruler (no focus); in the in-game walk. NOT SEEN: a focus chosen and perks to take, the confirmation
  dialogs from here, another character's lifestyle (read-only), a modded lifestyle.
- The Realm window (Mac, 2026-12-20, `app/realm.cpp`; CMyRealmWindow): the realm over the tabs, the tabs, the open
  tab, the income table a row a cell named by the game's words for its rows. Subjects: a card a vassal (the person,
  their title, skills, realm size, directive, contract, obligations "Taxes, Normal, +0.1"); Laws: the crown
  authority buttons, each law "Succession Law: Confederate Partition" opening the law change window (modelled,
  `app/law_change.cpp`). Driven for the walk save's petty king on all four tabs; in the in-game walk. NOT SEEN: a
  merchant's, nomad's, landless or administrative realm's tabs, many vassals (the compact list, the directives view),
  elections.
- The Council window (Mac, 2026-12-20, `app/council.cpp`; CCouncilWindow): a region a seat (the largest box around
  its `title` holding no other): the position (its description on Space), the councillor with their opinion, the
  skill named by its icon's frame ("Diplomacy 17"), then Appoint and the tasks as the fallback reads them (the
  chosen one "selected"). Driven for the walk save's petty king (no spouse, a bishop); in the in-game walk. NOT SEEN:
  a vassal's tabs (their liege's council), a vizier's, a nomad's, a ministry's or a patrician's layout, an empty
  seat, choosing a task (one with a county or a character to pick goes to the map), the tasks
  that cannot be chosen (icons whose tooltips are widgets: not read).
- The Court window (Mac, 2026-12-20, `app/court.cpp`; CCourtWindow): the tabs, then the tab. Court Positions: the
  salaries, the recruit decision, a region a position (the largest box around a `task_items` holding no other): an
  empty one a single row pressing its appoint button; a filled one the position, the employee with their opinion,
  "Aptitude: Poor" (its tooltip's line), the salary, Fire, Replace and Toggle Automation (shown by running the card's
  `_mouse_hierarchy_enter` state, CALLS THE ENGINE), the tasks as radio buttons (active: its ring shown). Your
  Courtiers: the character table. Prisoners: as the fallback reads it. Driven for the walk save (no positions
  filled, then a physician appointed through the appoint window, a task set); in the in-game walk with the
  appointment. NOT SEEN: prisoners (the walk save has none), the spouse's council seat among the positions, the
  unavailable positions unfolded, Fire and Replace pressed.
- The Intrigue window (Mac, 2026-12-20, `app/intrigue.cpp`; CIntrigueWindow): the tabs, then the tab as the
  window's rows read it, with the countermeasures as radio buttons named by their containers' tooltips (chosen:
  the ring icon shown) and each scheme a region whose target's row claims only the portrait (the odds and time
  left read after). Driven on all three tabs for the walk save (one personal scheme, no hooks, no secrets); in the
  in-game walk. NOT SEEN: a hostile scheme with agents, the agent picker, discovered schemes, hooks and secrets to
  blackmail or expose, a countermeasure chosen. The puppets' interaction counts are each named by the one picture
  with a tooltip beside them ("Diplomacy Interactions, 2"; 96aa8a2).
- The Military window (Mac, 2026-12-20, `app/military.cpp`; CMilitaryView): stops for the window's buttons, the
  tabs (found as a box of `tab_name` buttons: the Mercenaries tab's chosen state is not a pressed-in one), the tab
  as the window's rows read it; the regiments' grid built whole, each regiment one row named by its type (the
  tile's tooltip widget, "Light Footmen") whose Enter opens the regiment's window. Driven on both tabs, a regiment
  opened; in the in-game walk. NOT SEEN: the provincial armies tab, many regiments, event and hired troops.
- The Dynasty Legacies window (Mac, 2026-12-20, `app/dynasty_legacy.cpp`; CDynastyLegacyWindow): stops for the
  dynasty (the tree reader) and the tracks (each a region under its name: its motto, the legacies unlocked, read from
  the tooltip box that replaces the button and said "unlocked", then the rest as the window's rows). Driven: renown
  added by the console, Private Devotions unlocked through the game's confirmation; in the in-game walk. NOT SEEN: a
  legacy that asks for a trait (the confirmation's trait grid).
- The Trade window (Mac, 2026-12-20, `app/trade_window.cpp`; CTradeWindow, F5): stops for the header and tabs, the
  tab's rows, on Client Merchants the clients (each a region: the person by WindowRows::add_card, their company's
  coat of arms, the card's rows with the printed name left out), and a panel over the window (the traders' list,
  the leaderboard) with focus while it shows. Driven for the walk save (a feudal petty king: Trade Routes and
  Client Merchants); in the in-game walk. NOT SEEN: Trade Experience and a merchant's stats (merchant governments),
  the panels, routes of one's own.
- Personal Beliefs (Mac, 2026-12-20, `app/personal_beliefs.cpp`; CPersonalBeliefsWindow, Ctrl+Alt+R): stops for
  the left side (the faith, the slots' heading and count as one row, each held tenet a row with Reject and Swap, the
  fulfillment with the bar's thresholds left out) and the right (tabs, sort, each tenet one row: name, fulfillment
  it gives, popularity, its description; groups as regions; Doctrines: each doctrine "name, state" under its kind as
  a context and region). Picking (Swap, Add) moves focus to the list's heading and back to the row it left. Driven:
  Swap started, a tenet's tooltip, Cancel and Escape, the Doctrines tab; in the in-game walk. NOT SEEN: a tenet
  picked (it changes the save), an empty slot's Add, more than one slot.
- A holy site's window (Mac, 2026-12-20, `app/holy_site.cpp`; CHolySiteWindow): a stop for the window (the faith's
  icon named by the holder box's tooltip, the name and type one row, the count button named by its tooltip, short
  boxes of words one row, enshrined artifacts by their tooltips, headings as contexts and regions) and the inventory
  with focus while it shows. Driven: Rome in the walk save, the inventory opened and closed; in the in-game walk. NOT
  SEEN: an artifact to enshrine (the save has none), Remove and Enshrine pressed, a site not held by the faith.
- Arrange Marriage (Mac, 2026-12-20, `app/marriage.cpp`; CMarriageInteractionWindow): stops for the people (each
  side a person card, WindowRows::add_card, with its caption "Spouse" or "Recipient"; Clear Character; the prestige
  each gains), the list (check boxes, prompt, the character table) and, once someone is picked, the offer with focus.
  Driven: Find Spouse for the player, a candidate picked and cleared; in the in-game walk. NOT SEEN: a proposal sent,
  marrying off a child or courtier (the change buttons), a matrilineal or hooked offer.
- The culture reform's pickers (Mac, 2026-12-20, `app/culture_reform.cpp`; CCultureTraditionAdditionWindow and
  CCulturePillarReplacementWindow, `windows_layer`): one stop, each card a choice (WindowRows::add_choice, its glow
  the choice), the tradition grids built whole. Driven: Establish Tradition (31 Realm traditions, Astute Diplomats
  selected) and Replace Ethos; in the in-game walk. NOT SEEN: a tradition established or a pillar replaced (the save
  lacks the prestige), the replace-tradition form of the window, Replace Martial Custom.
- Windows of `windows_layer` and `middle` are stacked together by when they were opened (scan.cpp,
  stack_by_opening). Diverge Culture and the culture hybridization window are still read by the fallback (Diverge
  reads acceptably: headings as rows, each pillar's options as buttons with "selected").
- A market's button anywhere (add_part): the pictures after words ending in a colon are named by their tooltips
  ("The Munsterian Market, Unmet Needs: Your Holdings needing Cheese, ...").
- Modify Vassal Contract (Mac, 2026-12-20, `app/subject_contract.cpp`; CModifySubjectContractInteractionWindow): a
  stop for the contract (WindowRows::add_sectioned_part: each heading a context and a region; the signatures words
  first) and one for the result (the vassal a person card, a level and its bar one row, the effects once a change is
  proposed). Driven: Earl Rögnvaldr of Ormond, High taxes proposed; in the in-game walk. NOT SEEN: a change sent,
  a hook used, a vassal of another government (other obligations), the window opened by the vassal.
- Create Men-at-Arms Regiment (Mac, 2026-12-20, `app/men_at_arms.cpp`; CMenAtArmsTypeView): a stop for the kinds
  (WindowRows::add_pick: the entry pressed in while picked, the click on the button covering it) and, once one is
  picked, a stop for it with focus (TreeReader, as the regiment window). Driven: Pikemen picked; in the in-game walk.
  NOT SEEN: a regiment created (the walk keeps its gold), a kind that cannot be afforded, the title troops' form of
  the window (a title's coat of arms above the list).
- A siege's window (Mac, 2026-12-21, `app/siege.cpp`; CSiegeWindow): the title first, then TreeReader with two
  readings of its own (the soldiers named by their box's tooltip lines; a box of a few words with its own tooltip one
  row). A battle's window (Mac, 2026-12-21, `app/combat.cpp`; CCombatWindow, `top`): the battle's name, then
  TreeReader. Driven: the war on Desmond declared, the army marched on Tralee at the fastest speed, the battle and
  then the siege each paused as it opened; both in the in-game walk (last, as game time passes). NOT SEEN: a battle's
  later phases, siege weapons, an assault, a raid.
- A battle's result (Mac, 2026-12-21, `app/battle_summary.cpp`; CBattleSummaryWindow, `middle`): the outcome, the
  battle and its date, then TreeReader with three readings of its own in Details: the two lists each under its
  heading (a context: "Your Soldiers", "Enemy Soldiers"; the knights' "Your Knights (3)"), a regiment one row (its
  name, each number after its tooltip's first line), a knight one row (the person, their kills and prowess as the
  caption). Driven: opened from Alerts after the battle on Tralee, Details on all three tabs (Soldiers, Knights'
  Stats and Events); in the walk (Details, Soldiers). NOT SEEN: a defeat, gold or piety gained, the phases' tabs
  pressed, a battle with no knights.
- A war's end (Mac, 2026-12-21, `app/war_results.cpp`; CWarResultsWindow, `middle`): the outcome, Minimize, then
  TreeReader (the war and its dates, the opponent as a person, the letter, what the peace does, each side's losses
  named by their tooltips, what the war brought, So be it). Driven: the siege on Tralee run on until Desmond gave in
  (Victory); in the walk after the siege. NOT SEEN: a defeat, a white peace, a war ended as an ally (the contribution
  and war chest parts), a great holy war's beneficiary.
- The travel planner (Mac, 2026-12-21, `app/travel_planner.cpp`; CTravelPlannerWindow, `middle`): one stop, the
  header, then TreeReader with two shapes of its own: a travel option's empty slot (a button with no words and the
  caption beside it) one row named by the caption; a chosen option its name and cost in one row ("Make Haste, No
  Cost"; Space its tooltip) and its remove button after it, named by that button's tooltip. Driven: Visit a Silk Road
  Market toward Tabriz, Make Haste chosen in the option picker (read well by the fallback); in the in-game walk. The
  header's Close is not read: the game gives it no tooltip (Escape closes). NOT SEEN: Start Traveling, an entourage
  or caravan master chosen, Customize Route, Change Destination enabled, a travel with a cost.
- The dynasty tree (Mac, 2026-12-21, `app/dynasty_tree.cpp`; CDynastyTreeView, `middle`): a tree of people (each
  person WindowRows::person with the marks by their portrait, a person with children a group whose Right and Left
  are the game's Show and Hide Children, the children a frame later with "Loading" until then), "Expand to parent"
  first; then the dynasty's panel. Opens on the player saying only their row (GraphBuilder::entry_says_row_only).
  Driven: the walk save's Dál gCais, 57 people from Mog Corb down to the player's heir; Left and Right on the
  player, Enter on the heir and back; in the in-game walk. NOT SEEN: Expand to parent pressed, a founder's box
  (tree_header), a cadet branch's founder, someone of another dynasty in the tree. Open question 2 asks whether
  this shape is the one wanted.
- A title's history (Mac, 2026-12-20, `app/title_history.cpp`; CTitleHistoryWindow): the header, then each holder a
  region (add_card: the person with how and when the title came to them, the realm's coat of arms, the house), a
  holder-less entry its fate and date. Driven for the Petty Kingdom of Munster (4 entries); in the in-game walk.
- A market's window (Mac, 2026-12-20, `app/trade_market.cpp`; CTradeMarketWindow, opened from a market's button):
  stops for the header; the good picked (its name, "Surplus, +51", its price named by its tooltip "Buy Price", the
  tabs, Your Holdings, and on Buying/Selling the share and the traders); the holdings' needs as a table (headings
  "Holding" and the column icons' tooltips "Total need for Cattle"; each holding "Vedrafjord, 1st", its cells "Fully
  met" for the check or the number); the goods (each section's heading a context, the two balance buttons, each
  category a region whose first row is its cell named by its tooltip and its need, each good named by its tooltip's
  first line: "Beer", or "Cattle Surplus: 51.5" when the market has a balance for it); the owner and the market; a
  panel open (Trade Posts, Profit Routes, Distribution Routes, Profit Route Owners, Tolls), a stop with focus while it
  shows, each entry with a person in it read whole with the person last. Driven: Cattle and Fish picked, Buying,
  the traders, Profit Routes and Trade Posts opened and closed (focus back on their button); in the in-game walk
  (three scenarios). NOT SEEN: the Tolls panel (the market's owner only), Distribution Routes with routes, Selling,
  a monopoly, tradable amounts. A trader's name is read twice (their row and the text beside it).
- The Ledger (Mac, 2026-12-20, `app/ledger.cpp`; CLedgerWindow, Shift+F1): stops for the header and the ten
  bookmarks (named by their tooltips), the tab's controls (the window's rows; the sort dropdown "Sort by" in the
  game's word and its order button), the filters (a panel with focus while it shows), and the list as a table: the
  headings are the sort icons named by the game's own `sort_l_<icon's name>`, Enter sorting (and the order said);
  a row per entry built (its first line its name, its numbers named by their tooltips; each number under a heading
  its column, matched by screen position; others cells named by their tooltips; then its icon buttons). The lists
  are too long to build (42,303 characters): the rows are the entries in view, and the list is scrolled to keep
  focus in their middle (game::scroll_grid_centre, with the list's length from the grid's own extent,
  game::grid_extent). Driven on all ten tabs, a war opened, a column sorted, the filters opened and closed, 17 rows
  down and back up the characters; in the in-game walk (six scenarios). NOT SEEN: favourites (pinned entries, read
  as the window's rows), the artifacts' Reforge and claims, a ruler's dominance and legitimacy icons (no words).
  Holdings' numbers are named by their tooltips: the game lays its headings out apart from the cells.
- A character list of tens of thousands is slow: the Character Finder with Relation set to All (42,303 characters)
  took 1.7 to 3.3 seconds a key (0.4 on the hub), all of it building the table's graph (a row and its cells a
  character, every render). Not yet addressed; the Ledger reads only the entries in view for this reason.
- Message Settings (Mac, 2026-12-20, `app/message_settings.cpp`; CMessageSettingsWindow, Ctrl+Shift+M): stops for
  the header and tabs, the search field (named by its "Filter Group" heading), the kinds as a table (each group a
  region named by its fold button; its grid built whole; a kind's row its dropdown named by the kind, Space the
  kind's tooltip, the pause check box the next cell, named by its column), the footer; on the log, each message a
  region (one row of title, words, date; then whom it is about, its settings button, Discard). Driven: a dropdown
  opened, the search typed and cleared, the log after a few game years; in the in-game walk (a message sent by the
  console). NOT SEEN: a group folded (the game unfolds them all), the compact log, the Custom Message window.
- The House window's houses panel (Mac, 2026-12-20, `houses_list` in `app/dynasty_house.cpp`): a stop while it
  shows, focus there when it opens and back when it closes. Driven: opened from "2 Houses". The dynasty's members
  (CDynastyHouseMembersWindow) are read by the fallback with the shared character table; the dynasty tree is
  modelled (`app/dynasty_tree.cpp`).
- Windows of one layer are stacked in the order they were opened (`game/scan.cpp`, stack_by_opening; 2026-12-20): the
  game's own order is fixed and put the members window under the House window that opened it, so focus stayed on
  the House window.
- The Inventory window (Mac, 2026-12-20, `app/inventory.cpp`; CInventoryView): stops for the slots (the
  Antiquarian as a person or the empty position; a slot a row: its name, the artifact in it named by its tooltip's
  second line, "New 1" from the slot's badge, its years; Unequip; then the buttons under them) and the artifacts (the
  kind tabs named by their tooltips with their counts, the sort order, the dropdown as "Sort by" in the game's word,
  each artifact a region: one row of its name, kind, Equipped or New, years, Enter its card, then its buttons).
  Driven with three artifacts made by the game's debug events (debug.0301, 307, 317): a slot pressed (the list
  filtered to it), an artifact equipped, Court Artifacts; in the in-game walk (a sword made the same way). NOT SEEN:
  an Antiquarian appointed, claims listed, a court's artifacts listed, Reforge, Destroy and Details pressed.
- The Knights window (Mac, 2026-12-20, `app/knights.cpp`; CKnightsView): stops for the head (the tree reader: the
  accolade slots named by their tooltips, the knight cap and effectiveness as two rows, Invite Knights,
  Permissions), the list (its heading and count the context; the fixedgridbox built whole; each person a region:
  their row, their title's coat of arms, prowess, Force, Allow, Forbid or Recruit to Court), and the Permissions panel
  while it shows (focus goes there when it opens and back to where it was when it closes; its group headings are
  contexts and regions). Driven: both, Forbid then Allow pressed on a knight, the panel opened and closed; in the
  in-game walk. NOT SEEN: an accolade held (an acclaimed knight's slot), Create Accolade, Recruit to Court, the
  prowess and dropdown changed.
- The Levies and a regiment's window (Mac, 2026-12-20, `app/simple_windows.cpp`; CLevyView, CMenAtArmsView): one
  stop, the header first, then the shared tree reader; a stat's bare number named by its box's own tooltip
  ("Damage: 10.5", "Base: 10. Irish: +5%"). Driven: both opened from Your Armies, Space on a stat; in the in-game
  walk. NOT SEEN: a raised regiment, Increase, Decrease, Destroy or Change Stationed Holding pressed.
- A rally point's window (Mac, 2026-12-21, `app/simple_windows.cpp`; CRallyPointWindow): one stop, the header,
  then the shared tree reader. Driven: Rally Point in Thomond from Your Armies; in the in-game walk. NOT SEEN: Move
  Rally Point and a second rally point.
- Read well by the fallback and left to it (surveyed 2026-12-21): the Outliner (Ctrl+Q), Constructions (Ctrl+Comma),
  Situations (Ctrl+0, none for the walk save). Wars, Domicile and Royal Court open nothing for the walk save's petty
  king. Customize Title is a question (docs/questions.md).
- The activity planner (Mac, 2026-12-21, `app/title_pick_windows.cpp`; CActivityPlanner): its rows down the tree;
  the kind chosen says "selected" (`WindowRows::selected_when`, the glow's own condition evaluated in the button's
  contexts); while the planner picks a place (its stage 2) the map is its last Tab-stop, focus goes to where you
  stand, the pick's row is the planner's tooltip for the place (Enter its `SelectDestination`) and "In the list" the
  places offered; once picked, a placeholder holds focus until the options page shows and the place's help and
  option editor are hidden, a game frame on, then focus goes to its top. Driven: a feast (Luimneach, Inis, Ros Cré) and a pilgrimage (Pious then Worldly; Canterbury);
  in the in-game walk (`game.activity_planner_kind`, `_place`, `_options`). Its intent picker
  (CActivityIntentSelectionWindow, `app/simple_windows.cpp`): the header, the intents (the chosen one selected) with
  their descriptions, Cancel and Confirm (`game.activity_intent`). The guest list (Mac, 2026-12-21,
  `app/guest_list.cpp`; CActivityGuestListWindow): one stop down the tree (the categories, "selected" when invited;
  an empty special guest's slot named by its kind, "Honorary Guest"; a chosen one as a person under it, then the
  change button), the guests as the character table in a stop of its own. Enter on the empty slot lists the
  candidates; each row's last column is Select (`game.activity_guests`, `game.activity_guests_honorary`). Driven: a
  feast's 19 guests, the Earl of Ormond chosen as Honorary Guest. NOT SEEN: an activity under way's guest list, a
  second special guest, Right-click to clear, an activity with several places (a grand tournament's), Change
  Activity Type, starting the activity.
- The Factions window (F8) is read by the fallback: the walk save has no faction to model it from.
- A title's window (Mac, 2026-12-20, `app/title_view.cpp`; CTitleViewWindow): stops for the title (its header,
  Claimants, Title History, the titles above it), the tabs (only when a vassal swears allegiance to it), the de jure
  vassals under their "Inside ..." headings as regions, and the rest (the capital, the actions, the holder, the line
  of succession, each heir with their opinion). Driven on the walk save's Petty Kingdom of Munster; in the in-game
  walk. NOT SEEN: the Title Allegiance tab, a title held by someone else, a mercenary company's or holy order's,
  Customize Title's window modelled.
- A county's window (Mac, 2026-12-20, `app/holding_view.cpp`; CHoldingView): stops for the county (header,
  lieges, holder, culture, faith, and the five numbers named by their tooltips: popular opinion, control,
  prosperity, production, unmet needs), the holdings (tabs: the chosen one by the holding's name, the others
  "Holding 2"; the game writes nothing on them), the holding (its districts by their tooltips, its numbers, its
  own district with fort level and garrison). Enter on a district clicks its `district_button` (the slot holding
  the tooltip has no click; 2026-12-21) and opens the panel beside the window, a fourth stop named by its header:
  a district's buildings, their upgrades and the one chosen, Queue Upgrade, Replace District; an empty slot's
  "Construct New District", the chosen kind's cost, time, Construct and effects, Close last. Driven on the walk
  save's Thomond, switching to an empty holding; in the in-game walk (`game.holding_district`,
  `game.holding_construct`, `game.holding_building`). The kinds of district and the buildings to construct, and a
  kind's potential buildings, are pictures with no words (a tooltip only in debug mode): each is named by the game's
  own expression evaluated in the picture's data context (`game::text::evaluate_in`, `WindowRows::evaluated`,
  2026-12-21), "Assay District", "Citadel". NOT SEEN: the new holding list, sieges, raids, a foreign county, nomads'
  herds.
- A .gui expression evaluated in ONE WIDGET's data contexts (Mac, 2026-12-21, `game/text.h` evaluate_in; binding
  `Contexts`): what the game would show in a text of that widget. For lists of pictures the game names only in its
  data. LIVE on Construct New District and Construct New Building; bound on Windows too (c23bc62).
- The Declare War window (Mac, 2026-12-20, `app/declare_war.cpp`; CDeclareWarInteractionWindow): stops for the
  sides (each person, realm, Allies, soldiers and gold by their icons' concepts, then which is stronger), the casus
  belli (the list; once one is chosen, it, the objective, the outcome tabs and what the outcome brings) and the
  declaring (cost, Declare War, Automated Armies). Driven on Earl Muiredach of Desmond: a casus belli chosen and the
  war declared; in the in-game walk. NOT SEEN: many objectives (a fixed grid: only the rows in view are built), the
  options, a defender's allies, a top liege who may join, the allies list, warnings.
- A war's window (Mac, 2026-12-20, `app/war_overview.cpp`; CWarOverviewWindow): stops for the war (name, start, the
  score and its parts by their tooltips, the losses), the peace (tabs, then hostages, what the chosen tab brings,
  the answer and the offer's button), each side under its heading (war leader, realm, soldiers, Allies, the Pope's
  requests, which side is stronger). Driven on the declared war, Enforce Demands chosen; in the in-game walk. NOT
  SEEN: the allies lists, a war with participants, a hostage chosen, a great holy war, the casus belli icon's
  tooltip read (it is an icon with only a tooltip). The losses are read left side first, then the right, with
  nothing saying which side each three belong to but their order.
- Find Title (Mac, 2026-12-20, `app/find_title.cpp`; CFindTitleView, V with Ctrl): stops for the search (the field,
  named by the window's title) and the matches. Driven: "munster" and "desmond" typed, Tab back to the list; in the
  in-game walk. Enter in the field is the game's own: it opens the first match's window. NOT SEEN: a title held by
  no one told apart (the game greys its name).
- The Character Finder (C with Ctrl) is read by the fallback, whose list is the shared character table; its search
  is in its Filters window (modelled as character_filters).
- A law's window (Mac, 2026-12-20, `app/law_change.cpp`; CLawChangeWindow): stops for the laws (each group under
  its heading, a context and a region; the chosen one pressed in), the change (the chosen law's effects, the cost,
  Cancel, Change law) and the vassals (who approves, who opposes, each a person with "Approves" or "Opposes"
  after). Driven on the succession law, another picked; in the in-game walk. NOT SEEN: a law with tabs, a law
  passed, approving vassals.
- The court position appoint window (Mac, 2026-12-20, `app/court_appoint.cpp`; CCourtPositionAppointView): stops
  for the position (name, salary, description), the candidates (where focus starts: the list's controls, then one
  row a candidate with name, age, relation, personality, aptitude, skills by name and opinion, pressed in when
  picked) and the appointing (what the picked one would do, Appoint, Toggle Automation). Driven: a candidate picked
  and appointed; in the in-game walk. NOT SEEN: a long list (the grid is built whole here), filters used.
- A council seat's candidates (Mac, 2026-12-20, `app/potential_councillor.cpp`; CPotentialCouncillorWindow, a member
  of CCouncilWindow at +0xe8, known by the id "potential_councillor"): the seat (the councillor as a person under
  "Currently Appointed Councillor", Fire, "Skills, Diplomacy 17, ...") and the candidates (the shared character
  table, focus there). The shared table now has a last column wherever an entry has a button of its own with words
  (Assign, Swap, Reassign, Recruit): Enter clicks it, Space its tooltip; blank for an entry not built yet (the list
  scrolls to it as focus comes). Driven: Assign pressed (the game asked to confirm firing the Chancellor; cancelled);
  in the in-game walk. NOT SEEN: an empty seat, Swap and Recruit pressed, a list longer than the grid builds.
- The Faith window (Mac, 2026-12-20, `app/faith.cpp`; CFaithWindow): stops for the faith (header, the faith line
  with fervor), the tabs, the open tab. Beliefs: divergence, fulfillment, the heads of faith and rite as people
  under their captions, the tenets, sins and virtues by tooltip under their names, the doctrines under their groups
  (regions) as "kind, value" rows with their tooltips; the doctrine grids built whole. Holy Orders: each order (its
  rite's divergence named by the icon in its text), its leader, its interactions. Holy Sites as the window's rows.
  Driven: the three tabs; in the in-game walk. NOT SEEN: a faith with no head, Modify Rite pressed, Holy Sites read
  site by site as regions (each site is several rows with no heading of its own).
- The Culture window (Mac, 2026-12-20, `app/culture.cpp`; CCultureWindow): stops for the culture, the tabs, the open
  tab (read by the shared tree reader, `app/tree_reader.h`, which the Faith window also uses: the ethos, the pillars
  and the traditions each a row with its tooltip, "Traditions" a heading with its count "5/6" as its first row; the
  innovations under their groups), and the culture's head. Driven: both tabs; in the in-game walk. NOT SEEN: a
  reformation in progress, hybridize or diverge pressed, the eras named (the window names only the current one).
- The House window (Mac, 2026-12-20, `app/dynasty_house.cpp`; CDynastyHouseView): stops for the house (its coat of
  arms by tooltip, then the shared tree reader), the tabs, the open tab. Driven: both tabs (House Relations empty in
  the walk save); in the in-game walk. NOT SEEN: house relations listed, another house's window, Customize pressed.
- **Windows does everything the Mac does** (2026-12-08, and on 1.21.2 since 2026-12-20, in the VM;
  `docs/windows-todo.md`): "Mac" in the lines of this file says where a thing was first driven. On 1.21.1.1 both
  walks passed there against the Mac's own readings; on 1.21.2 the front-end walk and `core rowcheck` (the in-game
  walk did not finish in the slow VM). Gets in as a stand-in winmm.dll or through
  the launcher; no installer yet, and no ordinary x64 PC tried (`docs/windows-todo.md`).

- **The replay** (2026-11-21, `tools/replay.py`, `tests/replay`): every screen the walks read is snapshotted and
  replayed with no game, as taken and with key sequences; it runs in `tools/check.sh`. Every snapshot replays to
  the game's own reading. The stand-in game does not act on clicks, so a sequence across windows is several
  snapshots. The walk sets up the in-game states it reads with console commands (an event, a toast, a pop-up) and
  leaves without saving; it fails only on what does not drift (the model fits, the stops, no unlabelled row). It reads
  every modelled screen but four (tools/lint.py `UNWALKED`, with why).

## Not done

- Every window not listed above as modelled is read by the fallback.
- The map, beyond what is built (a title pick and the activity planner's place): a character picked on the map, the
  valid-targets section, the free cursor.
- Open research: the engine's own controller navigation.
- Open from the character-window work (2026-11-21):
  - Idea: the mod could turn the game's edge scrolling off for every player (devlog, 2026-11-21).
- `docs/design-notes.md` holds the remaining design ideas; the old planning documents and roadmap were retired.

## Facts about the game worth knowing

- Opening Switch Character and going Back makes the game mark achievements unavailable for that session (seen
  live 2026-11-20: "Achievements Available" before, "Not Available" after, the mod only clicking the game's own
  button and Back); the save on disk is unchanged until the game is saved again.

## Facts about the setup

- The project is MIT licensed (`LICENSE`; the user, 2026-11-18).
- The user's Paradox account is logged in (the first-run prompt was answered Yes on 2026-11-18, at their word).
