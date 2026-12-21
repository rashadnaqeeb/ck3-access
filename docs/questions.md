# Questions for the user

Choices made while modelling screens unattended (2026-12-20 on). Each was made by default, from the other mods or
from earlier decisions here, and is easy to change. Answer any you disagree with; the rest stand.

## Choices made by default

1. **The interaction window's order** (Send Gift, Imprison, Educate Child...): the window's own column, content
   first, then whether they accept with the reasons, then the Send button last (as wotr-access's vendor and the
   Stellaris mod's diplomacy). When the window has a list to pick someone from, focus starts on the list; once
   someone is picked, focus moves to the effects. After an option changes the answer, the new answer is said.
2. **Round options in the interaction window** (Set Relationship's twenty, 73 interactions have them): "Friend,
   radio button, selected". The chosen one is not called disabled, though the game greys it.
3. **The decisions are one flat list**, each group's name read when you cross into it, `Ctrl+Up` and `Ctrl+Down`
   between groups (your rule for small groups, Settings). Achievements, with groups of 13 to 73, is a tree; the
   decisions' groups here are 1 to 8, but a later game can have 20 to 40 in "Decisions". A tree instead?
4. **Effects and requirements are one row per block** ("Requirements, Met: You do not have the Trait:
   Excommunicated. Met: You are employing a Court Chaplain"), as the interaction's effects and the tooltips are,
   not one row per line. One row per line instead?
5. **The mod makes the game build whole lists it would build only in part** (`game::build_whole`): a list the game
   builds only as far as it is scrolled (the decisions of a group) is told to build every entry, so every entry is a
   row and type-ahead finds it. It writes one byte of the list's widget; the window looks the same. This is the
   first write to the game's objects (before, the mod only read, called and clicked). It is used only for short
   lists, never for lists of thousands (characters are read from the game's data instead).
6. **A requirement's mark is said "Met:" or "Not met:"** before its line (the game shows a green tick or red
   cross). Shorter words, or a sound instead, are possible.
7. **Inline icons are said as their concept's name** ("Gains Dread 10", "Pays Gold 108"), from the game's own words;
   an icon the game gives no concept to (a warning sign) still says nothing.
8. **A vassal on the Realm window's Subjects tab is a card, not a table row**: the person, their title, their
   skills in one row ("Diplomacy 10, Martial 19..."), realm size, directive, contract, obligations, in that order.
   The game's own list shows the cards; the courtiers' lists are tables (sortable columns) because they have no
   buttons of their own. A table for vassals too, with the card's buttons lost or moved?
9. **The number beside each law on the Laws tab is left out** (how many laws it could change to: the game prints
   "0" with no words). Say it ("2 available")? That needs words of the mod's.
10. **An icon standing for a vassal stance, a law or similar is said by the game's name for it** ("Courtly"), as
    the concepts' icons are (7).
11. **The court's tasks are radio buttons** ("Control Plagues, radio button, selected"), as the council's are pressed
    buttons the fallback calls "selected". An empty position's tasks (which cannot be given) are left out.
12. **The mod shows the court cards' Fire, Replace and Toggle Automation** by running the card's mouse-over state,
    as it does the character window's own buttons. The cards look hovered on screen while the window is open.
13. **A county's holding tabs are named "Holding 2", "Holding 3"**, the chosen one by the holding's name. The game
    shows only an icon of the holding's type on them, with no tooltip (it is commented out in its file). Naming
    each by its barony would mean reading the game's data rather than the screen; say if that is wanted.
14. **A list entry's own button is the character table's last column, with no heading** (a council seat's
    candidates: Assign, Swap, Recruit). `Enter` on the name still does what clicking the name does. The other choice
    was `Enter` on the name pressing Assign; the column keeps both.
15. **A doctrine reads as its kind then its value, joined by the list comma** ("Marriage Type, Monogamous"), as the
    Faith window prints the two on two lines; a label the game ends with a colon is joined with a space instead
    ("Divergence: 37%").
16. **A panel that opens beside a window takes focus, and closing it puts focus back** where it was opened from (the
    Knights window's Permissions, the House window's houses). The other choice was leaving focus where it was and
    the panel a Tab away.
17. **A window opened from another window is on top, whatever order the game keeps them in** (the dynasty's
    members opened from the House window had stayed under it: Enter seemed to do nothing). The rule is general: of
    one layer's windows, the last opened has focus.
18. **An artifact reads its name first, then its kind and rarity** ("Fine Sword, Weapon, 60 years, Equipped"); the
    window prints the kind above the name. A slot reads its name, then the artifact in it ("Weapon, Fine Sword").
19. **A market's goods category is a row, the first of its region** ("Cereals, -21", then its goods), not a name
    read on crossing into the group: the category has a tooltip (its needs and the goods that supply them) that a
    context could not open. A good is named by the game's own tooltip line ("Cattle Surplus: 51.5"), as the game
    shows no name.
20. **In a market's panels, an entry with a person in it reads its own words first and the person last** (a route's
    name, markets, capacity and profit, then "Owner" and the owner; a trader's numbers, then the trader). The game
    lays the trader's portrait first; reading the person first everywhere would put a route's owner before its name.

## Open questions

1. **Ctrl plus a letter while typing in a game field.** The mod's own screens (Ctrl+A Alerts, Ctrl+M Messages,
   Ctrl+R Resources, Ctrl+W In progress...) are global keys and work while you type in a field, so Ctrl+A opens
   Alerts rather than selecting the field's text. Should those keys stand down while a field is being edited (then
   Ctrl+A, Ctrl+C and Ctrl+V could go to the field), or stay as they are?

2. **The dynasty tree (Open Dynasty Tree on the House window's Dynasty tab).** Built meanwhile as a tree, the way
   wotr-access's trees and the mod's Alerts groups work: each person one row (name, age, relation, how they died,
   marks such as "Dynasty Head"), their children under them; `Right` shows a person's children and `Left` hides
   them (the game's own Show and Hide Children), `Down` and `Up` walk the rows as the tree shows them, `Enter` opens
   the person's character window. It opens on you, saying only your row. "Expand to parent" is the tree's first row;
   each person's "Hide rest of the tree" is left out (Left does the same for one branch). The other shapes proposed
   earlier: the map's places within places (the person, then "Children", then brothers and sisters; `PageUp` to
   the parent, `PageDown` back down), or the game's layout as a list with each person's generation said. Keep the
   tree, or one of those?

3. **Customize Title (a title's window, Customize Title) and the coat of arms designer.** The fallback reads the
   names (Name, Short Name, Adjective) well; the map colour is seven swatches with no words ("unlabelled, button"),
   and the coat of arms is a visual designer (Start From Scratch, Adjust Existing Design, Randomize, Copy, Paste,
   each opening layers of shapes and colours). Options: name each swatch by its nearest colour word (the mod's own
   words, nine languages) or by its red, green and blue values; leave the designer to Randomize and Paste (a design
   made elsewhere), or model it fully. Which, and is the designer worth the work?
