# Unreleased

- The activity planner is read (a feast, a pilgrimage and the like, from Activities in the hub): the chosen kind of
  pilgrimage says "selected"; on Destination Selection the map is the last Tab-stop, starting where you stand, with
  a row saying whether the activity can be held there and why ("You start a Pilgrimage to Canterbury. ..."), `Enter`
  on it picking the place, and the places offered "In the list". After a pick, focus goes to the top of the next
  page. An activity's intent picker (Reflection or the like on that page) reads its intents, the chosen one
  "selected", then Cancel and Confirm.
- An activity's guest list is read (Other Guests on a feast's planner page): the guest categories, each "selected"
  while invited (`Enter` invites or leaves out the category), the Honorary Guest (`Enter` on the empty slot, then
  the Select column of a guest's row, at the end of the row, chooses them), and the guests as a table.
- Fix: the game could crash a moment after the mod ran into a problem while asking the game for a text (the mod
  restarted, then the game closed). The mod now puts back what the game was in the middle of.

- Fix: `Enter` on a district in a county's window opens its panel (it did nothing). The panel is the window's last
  stop, named by the district: its buildings, their upgrades, Queue Upgrade and Replace District; on an empty slot,
  Construct New District with each kind of district by name, then the chosen kind's cost, time, Construct, effects
  and potential buildings; Construct New Building with each building by name (and, unfolded, the future ones).
- Fix: Activities in the hub's Screens opens the list of activities to host or join (a feast, a hunt...); it sent
  `Alt+A`, which opens only an activity you are already in. Government opens the government window where you have
  one (an administrative or republican realm), else says "Not available". Wars is gone from the list: the game has
  no list of wars (each opens from the top bar).
- The dynasty tree is read as a tree: each person with their age, how they are related to you, how they died and
  what marks them ("Dynasty Head"), their children under them. `Right` shows a person's children and `Left` hides
  them; `Enter` opens their character. It opens on you. Before, the tree stopped some fourteen generations down
  and never reached you.
- The travel planner is read: the destination, the entourage, the caravan master, each travel option (a chosen one
  as its name and cost, "Make Haste, No Cost", then its remove button), the speed and safety with the dangers on
  the route, the estimated arrival, the cost and Start Traveling.
- A siege's window is read: the siege's name first ("Siege of Tralee"), the fort's state, the besieger and the
  defender, the time left, the fort's level, the loot, the soldiers on each side ("Besieging Army: 627", "Garrison:
  184"), the daily progress, the siege weapons, the next siege event and the last one, and Assault Fort.
- A battle's window is read: the battle's name first ("Battle of Desmond"), each commander with their realm, their
  advantage and whether they attack or defend, each side's soldiers and routed soldiers ("Your Routed Casualties: 0"),
  the daily rolls, the advantage ("-3"; `Space` why) and each side's knights.
- A word and the number under it are one line where nothing else names the number ("War Score, 0%" in a war's
  window, "Unraised, 480/480" in the Levies window).
- A rally point's window is read whole: its local levies, Raise Local Army, all soldiers, and the raise, move and
  remove buttons.
- A battle's result (from "Victory!" or its like in Alerts) is read: the outcome, the battle and its date, each
  commander and realm, what you gained ("18, Fame"), each side's soldiers at the start, lost and surviving
  ("Initial Soldiers, 683"). In Details, each side's regiments under "Your Soldiers" and "Enemy Soldiers", one line
  each ("Levies, Total kills, 73, Troops count, 453/480, Total losses, 78"), and on the Knights tab each knight with
  their kills and prowess.
- The window at a war's end is read: the outcome ("Victory"), the war and its dates, your opponent, their letter,
  what the peace does, each side's losses ("Battle Losses: 101"; `Space` whose), what the war brought each party,
  and So be it.
- Intrigue's Puppets tab names each count of interactions by its group ("Diplomacy Interactions, 2"; `Space` lists
  them).
- Fix: two equal values in a row are both read (the enemy's "3 Knights" after yours was dropped as a repeat).
- Grant Titles and Revoke Title read the new domain size on one line ("New Domain Size: 3/5") and name the chance
  of acceptance ("Acceptance Chance: -73%, 0%"; `Space` the reasons).
- The army window names its numbers: "Monthly Attrition: 0%", "Supplies: 180/180", "Commander Advantage: 19", the
  commander read as a person with their opinion, and the army's soldier count with its breakdown on `Space`.
- Create Men-at-Arms Regiment (from the military window) is read: each kind of regiment one choice with its cost
  ("Pikemen, Gold 25"; `Space` the cost's breakdown). `Enter` picks one and moves focus to what it is: its soldiers,
  damage, toughness and the rest, what it counters, each terrain it fights well in, maintenance, its starting size and
  the Create button. Picking another kind moves focus there again.
- Fix: a regiment's terrain effects are all read, each terrain on its own line under "Terrain Effects" (only the
  first was read, so Light Footmen were said to fight well in forests but not in taiga or jungle).
- Modify Vassal Contract is read: each obligation's levels under its heading ("Feudal Taxes", "Feudal Levies",
  "Special Contract", each right; `Ctrl+Up` and `Ctrl+Down` between them), each level's effect and why it cannot be
  picked on the same line; the two signatures, each before its house; Reset. Then the vassal as a person with their
  opinion, the effects of the change, "Tax Level, +0.24" and "Levies Level, 48" (`Space` the breakdown), their
  opinion, Use a Hook and the confirm.
- Establish Tradition and Replace Pillar (or Ethos), opened from the culture window while reforming, are read: each
  tradition or pillar is one choice with its cost and time ("Astute Diplomats, Prestige 2000, 13 years"), "selected"
  once picked and "disabled" when it cannot be (`Space` says what it does and why not), then the total cost, Cancel
  and the confirm. Every tradition of the category is read, not only those in view.
- Fix: a window opened from another one is now the one read even when the game keeps it in a lower layer (Establish
  Tradition opened from the culture window was left unreachable behind it).
- Arrange Marriage (Find Spouse, or the interaction) is read: the two to be married, each with "Spouse" after how
  they relate to you, and whoever decides for the other ("Earl Wulfstan, ..., Recipient") with their realms; then
  Matrilineal, Grand Wedding, the prompt and the candidates as a table. `Enter` on a candidate picks them and moves
  focus to the offer (what the marriage means, the alliances, the options, whether they will accept and why, Send
  Proposal); the prestige each side gains is read with the people. Clear Character returns focus to the candidates.
- A holy site's window (View Holy Site on the faith window's Holy Sites tab) is read: the holder's faith ("Faith:
  Catholicism") and realm, the site's name and type ("Rome, Eminent Holy Site for Catholicism"), the artifacts that
  could be enshrined ("Enshrinable Artifacts, 0"), the special building in one line, then under their headings
  (`Ctrl+Up` and `Ctrl+Down`) the enshrined artifacts by name ("Bones of Saint Peter, Illustrious Pedestal Item,
  IV") and the empty slots, the total rarity, the effects, and the faiths it is holy to ("Orthodoxy, Christian
  Faith"). The inventory opens with focus in it and returns focus to its button when it closes.
- Personal Beliefs (`Ctrl+Alt+R`, or the fulfillment button) is read. The left side: the faith followed, "Your
  Personal Tenets (1/1)", each tenet held (name, popularity, what it does) with Reject and Swap, then your Spiritual
  Fulfillment and its level. The right side: each tenet in its group as one line, "Adaptability, Spiritual
  Fulfillment +10, Tenet Popularity: Neutral (111)", then what it does; `Space` its tooltip. Swap (or adding a
  tenet) moves focus to the list's heading, `Enter` on a tenet picks it, and focus returns when picking ends. On the
  Doctrines tab each doctrine is one line with what you know of it ("Equal, Known"), under its kind ("View on
  Gender"; `Ctrl+Up` and `Ctrl+Down` between kinds).
- The Trade window (`F5`) is read: the tabs, the tab's own controls, and on Client Merchants each client as a group
  (`Ctrl+Up` and `Ctrl+Down` between them): the person first ("Master Condla of the Luimneach Company, 34, Your
  Client, +11"), their company, its size, the tax they pay ("Total Tax, +0.0") and the interactions.
- A market's button (the Trade window's markets, the Realm window's Domain tab) says which goods its holdings lack
  after "Unmet Needs:", one by one.
- A title's history (Title History on a title's window) is read: each holder in turn (`Ctrl+Up` and `Ctrl+Down`
  between them) with how and when the title came to them ("Inherited, 1 July, 1063") and how they died, then the
  realm they held it in and their house. A time the title was destroyed reads as "Destroyed" and the date.
- A market's window (a market's button in the Realm window's Domain tab, a county's view or the map) is read. The
  goods come in their categories (`Ctrl+Up` and `Ctrl+Down` move between them), each category first with its unmet
  need ("Cereals, -21"; `Space` lists its needs and the goods that supply them), then each good by name with its
  balance ("Cattle Surplus: 51.5", "Iron Need: 11"); `Enter` picks one. The good picked is read above them (its
  surplus or deficit, its price, the Needs, Buying and Selling tabs), and on Needs the holdings that need it are a
  table: each holding with its priority, then whether each need is met ("Fully met") or what is still needed. The
  owner, Trade Posts, Profit Routes, Distribution Routes, prosperity and toll come last. The panels those buttons
  open (and the traders of a good) are read with focus in them, each route with its markets, capacity, profit and
  owner, and focus returns to the button when they close.
- Windows: the mod runs on game version 1.21.2 (it was off there since the patch).
- The Ledger (`Shift+F1`) is read: its tabs, then each tab's own controls (Toggle Filters, the tabs within it, its
  check boxes, "Sort by" and the order), then the list as a table. Each entry's row says what it is ("Invasion,
  Norway, England, 6 months"; a character's name, then their skill, age and place in the list); `Right` steps through
  its numbers, each named by the column it stands under ("Total Losses, 58"), then Add to Favorites and its other
  buttons; `Enter` opens it. `Up` from the first entry reaches the column headings, where `Enter` sorts by one. The
  list scrolls as you move through it, however long it is. The filters open with focus in them, and focus returns to
  Toggle Filters when they close.
- Message Settings (`Ctrl+Shift+M`) is read as a table: each kind of message under its group ("Character (10)";
  `Ctrl+Up` and `Ctrl+Down` move between groups) is its dropdown ("New Heir, combo box, Toast"), and `Right` reaches
  its Pause check box. The search field comes first, Reset to Default and Apply Changes last. The Message Log tab
  reads each message as one line (its title, words and date; `Space` gives the rest), then whom it is about, its
  settings and Discard, `Ctrl+Up` and `Ctrl+Down` moving from message to message.
- The Dynasty Legacies window (Open Legacies on the House window's Dynasty tab) is read: the renown and cost, then
  each legacy track under its name (`Ctrl+Up` and `Ctrl+Down` move between tracks): its motto, the legacies you have
  ("unlocked"), then the rest, `Enter` unlocking the next.
- The House window's "2 Houses" list is read with focus in it when it opens, and focus returns when it closes.
- Fix: a window opened from another window now takes focus even when the game keeps it under the first (the
  dynasty's members from the House window).
- The Inventory window (Inventory in the character window) is read: the Antiquarian, then each slot as one line
  ("Weapon, Fine Sword", "Crown, New 1") with Unequip after a filled one, then Court Artifacts, My Claims and
  Commission Artifact. Tab reaches the artifacts: the tabs by kind with their counts, the sort ("Sort by"), and each
  artifact as one line ("Fine Sword, Weapon, 60 years, Equipped"; `Enter` equips it, `Space` gives its details),
  then its buttons; `Ctrl+Up` and `Ctrl+Down` move from artifact to artifact.
- The Knights window (`Enter` on Knights and Accolades in the Military window) is read: the accolade slots, how many
  knights you may have and their effectiveness, Invite Knights and Permissions; then everyone who could serve, each
  with their prowess and Force, Allow and Forbid (the one in force said as selected), `Ctrl+Up` and `Ctrl+Down`
  moving from person to person. Permissions opens its panel with focus in it: minimum prowess, the House and Vassals
  choices, and the check boxes under Family and Relations, Court and Traits; closing it returns to Permissions.
- The Levies window and a regiment's window (`Enter` on Levies or a regiment in the Military window's Your Armies)
  are read: the name, the soldiers, the buttons with their costs, then each stat named ("Damage: 10.5"), with what
  makes it up on `Space`. In the Military window each regiment is now named by its type ("Light Footmen, 200, ...").
- The House window (a house's name, or House in the character window) is read: the house's coat of arms, name,
  founding, motto, its head, its members; the tabs; then on Dynasty the dynasty's name, head, splendor and legacies.
- The Culture window (`Alt+T`) is read: the culture, its tabs, then on Traditions and Pillars its ethos, each pillar
  and each tradition with its description on `Space`; on Innovations the eras, the current fascination and spread,
  then each innovation under its group (`Ctrl+Up` and `Ctrl+Down` move between groups); the culture's head last.
- The Faith window (`Alt+R`) is read: the faith, its tabs, then on Beliefs its divergence and your spiritual
  fulfillment, the Head of Faith and the Head of Rite, each tenet, the sins and virtues by name, and every doctrine
  with its kind ("Marriage Type, Monogamous") under its group (`Ctrl+Up` and `Ctrl+Down` move between groups);
  `Space` on any of them gives its description. Holy Orders reads each order, its rite's divergence, then its leader.
- The window for choosing a councillor (`Enter` on a seat's Appoint in the Council window) is read: the councillor
  holding the seat, Fire, their skills by name, then the candidates as a table where focus starts. Each candidate's
  own button (Assign, Swap, Recruit) is the table's last column; `Enter` presses it, `Space` says why it cannot be
  pressed.
- The window of a character interaction (Send Gift, Imprison, Sway, Educate Child and most others) is read in its own
  order: the people it involves, a list to pick someone from (where focus starts; once you pick, focus moves to the
  effects), the effects on each character under "Effects on ...", the options (check boxes, or round options of which
  you choose one), then whether they will accept, why, and the button that sends it.
- The Decisions window (`F9`) lists every decision under its group's name (`Ctrl+Up` and `Ctrl+Down` move between
  groups), each with why you cannot take it or what it does; `Enter` opens it. A decision's window reads its
  description, its effects, its requirements, then its buttons. The Great Projects tab is read under its headings.
- The lifestyle window is read: on Choose Lifestyle, each lifestyle by name; on a lifestyle's page, its tabs, the
  description, the experience, the focuses, then each perk tree with its perks row by row as drawn ("unlocked" for
  the ones you have), and your skills by name.
- The Realm window (`F2`) is read: your realm, its tabs, then the open tab, then your income ("Taxes, Vassals, 0.7").
  On Subjects each vassal or tributary is read as a card: the person, their title, their skills in one row, their
  directive and contract, and what they owe ("Taxes, Normal, +0.1"). On Laws each law reads with its group
  ("Succession Law: Confederate Partition"); `Enter` opens the game's window for changing it.
- Icons that stand for a vassal stance or a similar thing are now said by name: "Preferred by these Vassal
  Stances: Courtly, Glory Hound, and Minor Landholder", where before the mod said ", , and".
- A label and its number are read as one row ("Vassal Limit: 1/20"), and a title's name printed beside its coat of
  arms is no longer read twice.
- The Council window (`F4`) is read seat by seat (`Ctrl+Up` and `Ctrl+Down` move between seats): the position, the
  councillor with their opinion of you, their skill by name ("Diplomacy 17"), Appoint, then the tasks, the current
  one "selected".
- The Court window (`F6`) is read: its tabs, then on Court Positions each position under its name (`Ctrl+Up` and
  `Ctrl+Down` move between them). An empty one is one row, "Seneschal, No Character", and `Enter` opens the game's
  window for appointing someone. A filled one reads the person, their aptitude, their salary, Fire, Replace, Toggle
  Automation (which the game shows only under the mouse), then its tasks, the active one "selected"; `Enter` on a
  task sets it. Your Courtiers is a table, as in the character window.
- The Intrigue window (`F7`) is read: its tabs; on Schemes the countermeasure focuses by name as choices (the
  chosen one "selected"), then each scheme (`Ctrl+Up` and `Ctrl+Down` between them) with its target, odds and time
  left; on Hooks and Secrets the number of weak and strong hooks you hold and that are held on you.
- In the windows the mod reads, a number shown beside a picture is now named by the game's tooltip for it ("Number
  of Weak Hooks, 0", "Total Tax, 0.0"), and a button or check box named only by such a tooltip is no longer left
  out.
- The Military window (`F3`) has three stops: its own buttons (Automated Armies, Raise All Armies, Disband All),
  the tabs, then the tab, with labels and their numbers read together ("Men-at-Arms: 1/5", "Monthly Maintenance:
  Gold -0.4") and every men-at-arms regiment listed.
- A title's window is read: the title, Claimants and Title History, the titles above it, then its de jure vassals
  under "Inside your Realm" and each other realm (`Ctrl+Up` and `Ctrl+Down` between them), then the capital, the
  actions, the holder and the line of succession, each heir with their opinion of you. Names are no longer said
  twice there.
- A county's window is read: the county with its holder, culture, faith and its numbers by name ("Neutral (+1)",
  "Control Level -4 (30/100)", "Prosperity, 6"), then the county's holdings as tabs, then the chosen holding: its
  districts, taxes, levies, supply and its own district with fort level and garrison.
- Numbers the game shows only with an icon are named in more places, and shortened numbers such as "3.91K" are
  named too.
- The Declare War window is read: each side (the ruler, their realm, allies, soldiers and gold, then which is
  stronger), the casus belli to choose from, then for the chosen one the objective, the outcome tabs and what each
  brings, then the cost and Declare War.
- A war's window is read: the war, its score and its parts by name, the losses, then the peace tabs and what the
  chosen one brings (hostages, terms, whether they would accept, the button that offers it), then each side under
  "Attackers" or "Defenders".
- A resource's icon before an amount is said ("Cost: Prestige 100", "Tax: Gold 1.7").
- A person whose opinion of you is only in their tooltip now has it read with them.
- Find Title (`Ctrl+V`): the search field first, then the matching titles as their own stop (`Tab` from the field).
- A law's window is read: the laws under their groups' headings (`Ctrl+Up` and `Ctrl+Down` between groups), then
  the chosen law's effects, cost, Cancel and Change law, then the powerful vassals who approve or oppose.
- Appointing a court position: focus starts on the candidates, each one row with their age, relation,
  personality, aptitude, skills by name and opinion of you; `Enter` picks, then Appoint is in the next stop.
- Fix: an icon's name is no longer said twice when the game writes the same word just before the icon ("in exchange
  for Gold", not "Gold Gold").
- A requirement's line now says whether it is met: "Met:" or "Not met:" before it.
- Icons in the game's texts are now said as words: "Gains Dread 10", "Taxes: Gold +1.7/month", where before the mod
  said "Gains 10".

- Works with the game's 1.21.1.1 patch, on the Mac and on Windows.
- Windows now has everything the Mac has: the whole main game screen with your ruler, the map and marching armies,
  toasts, alerts and messages that can be dismissed, lists of characters as tables, the character window's hidden
  buttons, picking titles on the map for Grant Titles and Revoke Title, the date, speed and pause keys speaking, and
  links inside texts and tooltips.
- Windows: if the mod does not know your version of the game, it says so in the game's language.
- Fix: in the character window a relative could be named as somebody else (your brother read as you) after you had
  looked at another character, and the last lines of a long window could stay out of date.
- Fix: Spiritual Fulfillment stays on the main game screen, after your rite. It went away a few seconds after a game
  loaded, because the game shows it only while the mouse is over the rite's button.
- Fix: when a game loads or starts, the mod waits for the game to fill in its screen. It could say "Paused" or a blank
  edit box first, start on the map, or say "Rite" for your rite's name.
- Fix: starting a new game no longer says "Loading" and the tip twice.
- Fix: the Offers in Alerts (`Ctrl+A`) no longer have Dismiss all, which rejected every one of them. The alerts and
  the tips still do.
- Playing with mods that change the game's windows: a button a mod adds to a window the mod reads (the character
  window, an event, the menus) is read in a last section, "Other", and a part a mod renames or removes costs only
  its own line instead of the whole window falling back to the plain reading. Whether you are in a game no longer
  depends on the top bar's name.
- The mod's settings (`F12`) are now kept in your own folder (on the Mac `~/Library/Application Support/CK3Access`,
  on Windows `%APPDATA%\CK3Access`), so updating the mod keeps them. They open over everything and stay open until
  you close them, whatever the game opens meanwhile. The tabs are read as "Categories"; a reset says what it reset.
  `Shift+Up` and `Shift+Down` are taken only on the settings screen.
  - Settings saved by the earlier test version are not carried over.
- The settings have an Input tab: every key of the mod can be changed there (`Enter` on a command, then the new
  key), added to or cleared (`Backspace`). The main game screen's list of screens says the keys you chose.
- The character window's Traits group shows every trait: opening it presses the game's own "show all traits".
- Every small confirmation the game shows is read as a dialog (title, message, then its buttons), including the ones
  the mod did not know by name, such as confirming a dynasty legacy perk.
- Loading a game starts on the main game screen's Character section, not where the previous game was left.

- `F12` opens the mod's settings, from anywhere, in tabs. Map: which items a place says after its name (holder,
  direction, days, crossing, culture, faith, garrison, terrain, prosperity, winter severity) and in what order,
  separately for the main map, the army window, Grant Titles and Revoke Title; `Enter` turns an item on or off,
  `Shift+Up` and `Shift+Down` move it. In a map, `F12` opens on that map's items. UI: turn off the role ("button")
  or the position ("2 of 6") every control says. Culture and faith now come after the days.
- Map: each place now says its holder right after its name, then a barony's or county's culture and faith, then
  the direction and days. With an army to move, a barony also says its garrison. "Under it" is now
  "Contains". `Enter` on the place you are on opens its title's window. `Shift+S` goes back to your capital.
- Letters typed with `Shift` held no longer start a search, so they are free for shortcuts.
- In any tooltip page, `Enter` on a line with a clickable name (a holder, a title) does what clicking it does: the
  holder's line in a place's page opens his character window, a barony's too.
- Grant Titles and Revoke Title: the map's pick row says whether you can grant or revoke before the realm it is in.
- The main game screen's Map section is now the map itself: places within places, from baronies up to empires,
  starting at your capital. It lists where you are, what is under it, and its neighbours (clockwise from north, with
  the direction, an army's days to get there, and any river or strait on the way). `Enter` goes to a place, `PageUp`
  up a level, `PageDown` back down; the camera follows. The map-mode buttons are no longer listed there.
  - Sea zones are listed as neighbours up to the duchy; around kingdoms and empires their seas are (the Irish Sea, the
    English Channel). `PageUp` on a sea zone goes to its sea, and on up to the ocean.
- The army window opens on the map, at the army's barony (the window's own rows are the section before it). Every
  barony and sea zone there offers "March here" with the game's forecast of the march: `Enter` orders it,
  `Shift+Enter` adds a waypoint, `Ctrl+Enter` marches without gathering. The neighbours' days there are at the army's
  own speed.
- Grant Titles and Revoke Title have the map as their last section: a county or barony there says whether its title
  can be granted (or revoked) and why not, and `Enter` selects it. "In the list" at the end goes to each of the
  window's titles.
  - Taking a title back out of the selection is done in the window's list: on the map, as in the game, a click only
    selects.
- Fix: a check box with its name beside it in a window the mod has no model of (Use a Hook in Revoke Title) says that
  name, and the name is no longer a row of its own.
  - `Shift+PageUp` climbs the world's geography instead of the titles: from a duchy, kingdom or empire to its part of
    the world (Britannia), then Western Europe, then Europe, each listing what is in it and what borders it.
- Fix: Toggle Filters on the character window's Courtiers and Subjects lists opens the filters as a dialog, as it
  does in Arrange Marriage.
- When a game patch or an interface mod changes part of the hub, Alerts, Messages, Resources, In progress, a toast
  or the DLC list, the screen says so once and reads what it still can, instead of leaving that part out without a
  word.
- Fix: sorting a list of characters by a heading (Name, Age, Opinion, Prowess) says the new order once, not the old
  one first.
- Fix: following a name in Memories (with `Enter`) lands on that person's name in the character window.
- Fix: Memories left open after the character window closes is read at once from its first memory, without the
  window beneath being read first.
- View Kills opens the kill list as the character window's last section, focus on the first person killed: a table
  of them, each with how and when they died, then their skills, faith, culture, house and traits. `Escape` there
  closes it and puts you back on the button.
- The character window, for other kinds of character:
  - The dead say how and when they died, after their name (in the window and wherever they appear as a person).
  - Someone without a realm (a courtier, a prisoner, the dead) has "Unlanded" and where they are ("At your Court in
    Thomond", "Imprisoned by you in Thomond") in the Realm section.
  - A realm with a treasury (the Papacy, an administrative or a republican realm) reads it; a trading republic also
    its trade posts and its trade expertise.
  - A courtier's liege or host says the courtier's opinion of them ("Tazone da Baggio's Opinion of Podesta
    Giordano, +13"); a co-ruler or spouse beside the portrait says their opinion of you.
  - Diplomacy says how many there are when the game shows it ("Diplomacy, 27" for a nomad).
  - Fix: a person with no relation to you no longer has their personality ("Balanced") read as their relation.
- The character window's Diplomacy is a group like Titles and Claims: opening it lists every war, alliance and truce
  (the window shows four), each named by what it is ("Attacking ... in the ...", "Allied to ..."), the details and the
  war score after. As in the game, opening it shows the diplomatic map mode, and closing it the realms map mode.
- Fix: opening another character in the character window (an ally from Diplomacy, a person from Memories) no longer
  reads a row of the last one on the way to the new name.
- Fix: a person whose opinion of you is 0 was read as "0" instead of their name.
- Alerts (`Ctrl+A`) leaves out Offers, Alerts or Tips when there are none; with nothing at all it says "None".
- Fix: closing a group of tips with `Left` closes it at once; it took a second press.
- `Enter` on a line of the game's text with a clickable name in it opens what a click on the name opens; with
  several names, a list of them to pick from.
- Memories: the character window's Memories button opens them as the window's last section, and focus goes to the
  first memory. The section has the text, the character and the sort order (which says "Newest" or "Oldest", and the
  new one when pressed); then the memories, one line each with its date (`Enter` opens the person in it, `Space`
  their tooltip); then copy, pin and close. `Escape` there closes the memories and puts you back on the button.
- Fix: the character window's View Kills button now opens the list of those the character killed.
- Fix: the character window's customize, memories and lifestyle buttons now open what they say; `Enter` on them did
  nothing.
- Coming up into a row of tabs (the character window's Family, Relationships...) lands on the chosen tab, not the
  first.
- The character window's modifiers count every one ("Modifiers, 6", not the 4 the window shows). Opening the group
  shows the game's full list, each with its description and stacks; a character with more than eight titles or
  claims has the full list of them when their group is opened. `Tab` out of the section closes the list and the tabs
  come back.
- Fix: opening the same window again right after closing it (`F1`, `Escape`, `F1`) reads where you land.
- Messages, Resources and In progress play the game's own window sounds when they open and close (Alerts has the
  game's own sound already).
- Fix: closing a window no longer reads a stray row first (closing Arrange Marriage said "Name, button").
- A character's interactions (`Backspace` on a person) are read as their own screen: the interactions under their
  groups (Diplomacy, Personal, Hostile...), each saying when it cannot be done and why; "2 more..." shows the rest of
  its group under it. `Tab` reaches pin, customize and go to location.
- Toasts: `Enter` on the title, or on a description without links, dismisses; the next toast is then read from its
  title. The other character's portrait reads their name, then their opinion.
- `Enter` opens and closes a group, as `Right` and `Left` do.
- `Space` on something with several links lists them, each read with its own tooltip; `Space` or `Enter` opens one.
- A button named by its tooltip says its new state when pressed ("Sort Order: Descending").
- In a list of characters, the Name, Age, Opinion and Prowess headings sort too (the game's Sort by options).
- Fix: the character window's modifiers, claims and titles read their names; a grandparent's title is no longer read
  as a grandparent.
- Coming back to the main game screen no longer says the date, speed and pause; `Shift+T` still does.
- The character window (`F1`, or any character you open) is read in four sections, `Tab` between them: the character
  (name and age, how they relate to you, the people around them such as spouse, heir, liege or host, the traits as
  a list you open with `Right`, the skills on one line, faith, culture, house, modifiers); the realm (gold,
  prestige, piety, legitimacy, soldiers, the primary title, domain, titles and claims); the tabs (Family and
  Relationships by heading, Courtiers and Subjects as tables); and the window's buttons (customize, memories, lifestyle, inventory, pin, close; the game shows the first four
  only under the mouse). A person reads as name,
  age, relation and opinion: `Enter` opens them, `Backspace` their interactions, `Space` their tooltip. `Space` on
  the skills lists each skill's breakdown. A group with more people than the window shows (more than seven friends
  or children) ends with "Show all": it shows that group alone, and Back returns. Opening another character from
  the window moves you to their name.
- A list's Toggle Filters button opens the filters as a dialog: set what you want and press Close (or `Escape`).
- Lists of characters are read as tables, in every window that has one (your court, a ruler's subjects, Arrange
  Marriage, Find Character and the rest): every character in the list, not only those on screen. Down the first
  column reads each one (name, age, relation, opinion); `Left` and `Right` go through the columns (age, relation,
  opinion, the five skills, prowess, faith, culture, house, traits). `Up` from the first row reaches the column headings,
  where `Enter` on a skill sorts the list by it (again for the other order). Typing a name jumps among the rows.
  `Enter` on a row does what clicking it does, `Backspace` opens its interactions, `Space` its tooltip. The list's
  sort and filter buttons come before the table.
- The outliner (`Ctrl+Q`), the ruler objective panel and the panels that ask you to pick a place on the map now open
  like windows: focus goes to them, and `Escape` closes them. The main screen no longer reads the map's coats of
  arms or the Raise All Armies button at its end (the Military window, `F3`, has it).
- A message the game merged others into ("You, Ulf and 2 others ...") is announced again when another joins it, and
  `Space` on it offers "2 others", which lists their names. Linked words of this kind are followed in any text,
  and in tooltips too (a holding's Supply Limit opens its breakdown), including in a mod's texts.
- Message pop-up windows, the tutorial and advice window, and earned achievements are read.
- In progress names each item ("Scheme: Sway Pope Alexander II, 20%").
- Toasts open at once as a pop-up and stay until you dismiss them (`Escape`); the game holds them meanwhile.
- New messages, alerts and offers are announced as they come.
- Events are read as their text, then their options; `1` to `9` move to an option, `Enter` picks it.
- `Ctrl+A` opens Alerts from anywhere in a game: offers (with the days left), alerts and tips, each group ending
  with Dismiss all. `Ctrl+M` opens Messages: the message feed, newest first; `Enter` opens what a message is about.
- `Delete`, like `Backspace`, does an item's second action: the game's right-click, which dismisses an alert, a tip
  or a message.
- The main game screen is read as four sections: Character (your ruler, then your resources with their monthly
  change), Map (the map modes), In progress (wars, schemes and the like) and Screens (every window with its key).
- `Ctrl+R` lists your resources and `Ctrl+W` what is in progress, from anywhere in a game.
- In a game, from anywhere: `Shift+Space` pauses and unpauses, `Shift+1` to `Shift+5` set the speed, and `Shift+T`
  says the date, the speed and why the game is paused.
- In a game, the game's own `F` and `Alt` keys for its windows work (`F1` your character, `Alt+R` faith...), and its
  letter keys for windows work with `Ctrl`: `Ctrl+C` find a character, `Ctrl+V` find a title, `Ctrl+Q` the outliner,
  `Ctrl+Shift+M` message settings, `Ctrl+0` situations, `Ctrl+Comma` constructions.
- On a Mac, `Cmd` counts as `Ctrl` only with the arrows now; `Ctrl` is `Ctrl` for everything else.
- The in-game menu (`Escape` in a game) is read as its own screen, "Menu": Resume to Exit Game, then Account,
  Settings, Achievements and Game Rules (which says whether this is an Ironman game and whether achievements can
  be earned), then the version. Coming back from one of its windows lands where you were.
  - Save Game: focus starts on the save's name (`Enter` to type, `Enter` again saves), then Save to Cloud, your
    saves (to save over one), Show invalid, Cancel and Save.
  - Load Game in a game reads like the main menu's Load.
  - Exit Game: save first or not, Exit to Main Menu, Exit to Desktop, Cancel, as one list.
  - Switch Character: the character picked (name, traits, heir, faith, culture, house, realm), the tabs, Start,
    Random Character and Observe, the ways to create a character, the options, the map modes, the DLC, and Back.
    Picking a character on the map is not possible yet, and the Landless Rulers list shows only its first few
    rulers. Opening Switch Character at all makes the game turn achievements off for that session.
- Fix: a check box no longer says "off" as its window closes.
- Typing in a text field: the mod no longer repeats each character you type (your screen reader already does), and
  `Backspace` or `Delete` says just the character removed, without "deleted".
- Fix: leaving a text field, a dropdown's list or a tooltip page no longer says the window's name again.
- Fix: pressing `Enter` to finish typing no longer says "blank".
- Achievements: the list is now a tree. Each difficulty group ("Easy - 20 / 41") is one item; `Right` opens it,
  `Left` closes it or goes back up to it. Groups start closed, and letters find a group, or an achievement in an
  open group.
- On a Mac, `Cmd+Up` and `Cmd+Down` now jump between groups and regions (in place of `Ctrl+Up` and `Ctrl+Down`, which
  macOS keeps for Mission Control). Windows keeps `Ctrl`.
- A launcher of the mod's own, in place of Paradox's (`CK3 Access.app` on the Mac, `CK3Access.exe` on Windows):
  playsets, DLC and mods picked with the keyboard in plain lists, and `Play` starts the game with the mod in it.
  Mods are put in load order with `Shift+Up` and `Shift+Down`. The README's "The launcher" section has the keys.
  - The first playset is what Paradox's launcher last used.
- The loading screen is read: "Loading", then the tip or quote shown on it. `Up` reads how far the loading has got;
  `Space` on the tip opens it as a page, where its linked words can be followed.
- While the game starts up, and when you leave a game for the main menu, the mod says "Loading" until the main menu
  is ready, and no longer reads stray parts of other screens just before it. `Up` or `Down` says "Loading" again
  while you wait.
- Fix: on a slow computer the main menu could start on the version line instead of Continue. Wherever a screen's
  usual first item appears a moment after the screen itself, focus now goes to it when it appears, unless you have
  already pressed a key.
- Fix: a screen the mod knows no longer falls back to the plain reading of every control and text just because the
  game took a few seconds to show part of it.
- `Tab` now names the section it moves to wherever the first item alone would not say where you are:
  - New Game: Start date, Bookmarks, Characters, Selected character, Game options and DLC.
  - Load Game: Save games, and Selected save once you have picked one.
  - Join Game: Filters, and Sort by for the column buttons.
  - Host Game: the page you are on (Game Setup or Game Info).
- If the mod runs into a problem it now restarts itself and says so ("CK3 Access ran into a problem and
  restarted"), then reads the screen again. If that keeps happening it stops and tells you to restart the game,
  instead of going silent.
- If a game update changes a window the mod knows, that window is read in the plain way (every button and text in
  order) instead of not being read at all.
- The main menu is read aloud and can be used from the keyboard: `Up` and `Down` through the menu, `Tab` to its other
  sections (the smaller buttons, the Character of the Week, the links and expansions, the version line), `Enter` to
  activate.
- An item's tooltip is read after the item itself, once its name, kind, value and position have been said.
- `Space` opens the focused item's tooltip as a page to arrow through; `Escape` leaves it.
- Words with a tooltip of their own can be followed: `Space` on a line of a tooltip opens the tooltip of the word
  on it, or a list called Tooltips when the line has several; the same on an item whose own text has such a word
  ("Culture: Polabian"). This goes as deep as the game's tooltips do, and `Escape` steps back one level.
- Typing letters jumps to the item with that name.
- Pictures without text, such as the expansion icons, are named from their tooltips.
- The achievement shown with the Character of the Week reads as "Suggested achievement:" and its name, then
  whether you have it and what it asks.
- Settings is a proper screen. The pages (Game, Graphics, Audio) are tabs: `Up` and `Down` to move, `Enter` to
  switch. `Tab` goes to the page's settings, one list for the whole page: a group's heading is read when you move
  into the group, and `Ctrl+Up` and `Ctrl+Down` jump from heading to heading. Each setting reads as one line with its name, kind and value: `Enter` flips a check box or opens a dropdown's
  options as a list, `Left` and `Right` change a slider, `Space` reads the setting's tooltip. A setting that needs
  a restart says so. `Tab` again reaches Discard Changes, when there is something to discard, and OK.
- `Ctrl+Up` and `Ctrl+Down` also jump between the main menu's groups (Single player, Multiplayer, Exit; the links
  and the expansions).
- The mod scrolls the game's lists itself as you move: scroll bars and their arrow buttons are no longer listed.
- Check boxes, sliders and dropdowns are read with their state and can be operated in every window.
- Game Rules is a proper screen. It opens on the list of rules, all of them (the game only draws the few in
  view; the mod reads every one and scrolls the game's list along): each reads as its name, its chosen setting and
  what that setting does. `Enter` lists the rule's settings, each with what it does and a warning when it turns
  achievements off; `Enter` picks one, `Escape` leaves it as it was. `Space` opens the description as a page, where
  its linked words can be followed. Typing letters jumps to a rule by name. `Shift+Tab` reaches the category
  filter, the saved presets (a list, Save and Delete), and Ironman and Achievements; `Tab` reaches Reset to
  defaults and Apply. Nothing changes until Apply; `Escape` closes without applying.
- New Game is a proper screen. It opens on the chosen bookmark and reads its story. `Up` and `Down` through the
  bookmarks, `Enter` to choose one; `Shift+Tab` to the years (867, 1066, 1178); `Tab` to the bookmark's characters,
  each read as name, dynasty, title and how hard the start is. `Enter` on a character picks them and reads their
  panel; `Tab` then goes through their details line by line, ending at Start. Further on: Play as any Ruler; the
  options (Game Rules, Difficulty as a list with what each setting does, Ironman Mode, Achievements); the DLC; and
  Start Tutorial and Back. `Escape` goes back to the main menu.
- The welcome that offers the tutorial is read: the welcome itself, then the two tutorials with what each is.
- The DLC List is a list: each DLC with whether it is enabled, then what it is. `Enter` visits the store page.
- The main menu remembers where you were when you come back to it, and no longer says "No Save Game found" for the
  second it takes the game to find your saves.
- Load Game is a proper screen: the saves as a list (the file name, the ruler, then what the small pictures say:
  cloud save, Ironman, missing mods, a different version). `Enter` selects a save and reads what the game shows
  about it; `Tab` goes through those details line by line, then Delete Game and Load, then Show Invalid Savegames,
  Back and Delete All. Typing letters jumps to a save by its file name.
- A check box that has its caption beside it is read as a toggle with its state, not as a plain button.
- Text fields can be typed into. `Enter` on one starts typing: letters are read as you type, `Backspace` and
  `Delete` say what they removed, `Left`, `Right`, `Home` and `End` say the character the caret lands on. `Enter`,
  `Escape` or `Tab` ends typing and reads what the field holds.
- The game's small dialogs ("Are you sure...", notices) are read: the title, then the message, which has focus so
  it can be read again; `Tab` goes to the buttons. `Escape` cancels.
- Achievements is a proper screen: the filter (All, Unlocked, Locked), then every achievement in one list, each
  with whether you have it and what it asks. The difficulty group is read when you move into it, and `Ctrl+Up` and
  `Ctrl+Down` jump from group to group. Typing letters jumps to an achievement by name.
- The Encyclopedia is a proper screen. It opens on the page's entries: each reads its heading, then its text;
  typing letters jumps to an entry by its heading, and `Space` opens the text as a page where its linked words can
  be followed. `Tab` reaches the pages (All Pages, Game Concepts, Traits and the rest; `Enter` switches) and the
  game's own search: type into the field and press `Enter`, and the mod says how many entries the search left.
- Credits can be read at your own pace instead of waiting for them to crawl by: one row per name, with the role
  and the department read when you move into them. `Ctrl+Up` and `Ctrl+Down` jump from department to department,
  typing letters finds a name, `Tab` reaches Back and Pause.
- A button whose caption changes when you press it (Pause becoming Continue) says its new caption.
- Coming back to the main menu from Credits lands on the Credits button, not on the version line.
- The Paradox Account window is a proper screen: your e-mail (starred out, as the game shows it) and user name
  each read as one line, then Change Username, the Steam login check box, Close and Log out. Each page of the
  window says its title when it opens. On the main menu, Account says whether you are logged in.
- Host Game is a proper screen. It opens on what to host: the start dates and your saved games in one list, the
  chosen one read with its description. `Tab` reaches the tabs (Game Setup, Game Info), then the tab's page:
  Visibility as radio buttons (Private, Public) with what each means, the Game Name and Password fields, Auto-accept
  Hot Join; or the version, checksum, DLCs and mods. Then Host Game and Back. `Escape` goes back.
- Join Game is a proper screen. It opens on the list of public games, a table: `Up` and `Down` through the
  games, each read as its name, players, status, and whether it needs a password; `Left` and `Right` through a
  game's columns (Players, Status, Checksum, Password) with the column's name; `Enter` joins the game.
  `Shift+Tab` reaches the sort buttons, which say when the list is sorted by them and in which direction, and
  the filters (No Password, Same Checksum, a search field, Refresh). `Tab` reaches Join Private Game (the Server
  ID field, paste, Join via ID), Back and the version line. `Escape` goes back.
- Exit to Desktop really exits. After you had followed a linked word, the game's window closed but the game
  kept running unseen (Steam went on showing it as running) until it was force-quit.
- When the game has been updated to a version the mod has not been checked against, the mod says so once and stays
  off, instead of reading the new version wrongly.
- Windows the mod does not know yet are read as a plain list of their controls and texts, in the game's order.
  `Escape` closes them.
- The mod speaks in the game's language, in all nine the game ships.
