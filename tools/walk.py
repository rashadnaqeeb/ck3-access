"""The regression walk: opens every modelled screen in the running game, checks what does not drift, and takes a
snapshot of each for the replay (tools/replay.py).

What it CHECKS on every screen (and fails on): the mod's screen is the one expected (its model fits: not the
fallback, no "THE MODEL DOES NOT FIT" since the walk began), it has the same Tab-stops as when last recorded, and
no row is unlabelled or empty. What it only REPORTS: the words that changed since the recording (a day passing,
a child born, the Character of the Week, another save: the game's state, not the code). The words are the
replay's to check: it runs the code against snapshots that never move on.

  uv run tools/walk.py              the front end: walk, check, take snapshots (into snapshots/new/), check that the
                                    replay reads each new snapshot as the game did; exit status 1 on a failure
  uv run tools/walk.py record       the same, then record: the readings, and the new snapshots replace the replay's
                                    (and the replay's outputs for them are recorded)
  uv run tools/walk.py only NAME... the front end, only these screens (main_menu, new_game, settings, ...)
  uv run tools/walk.py --win ...    the same against the game in the Windows VM (tools/ck3.py --win), with readings
                                    of its own (and no snapshots)
  uv run tools/walk.py ingame [record]
                                    in a game: loads the fixed save `ck3access_walk` (this machine's save games; make it
                                    again with Save Game from any game if it is lost), sets up each scenario of INGAME
                                    with keys and console commands (an event fired, a toast sent, a vassal's window
                                    opened), and exits to the main menu WITHOUT SAVING, so whatever a scenario did to
                                    the game is gone. It never unpauses.
  uv run tools/walk.py [--win] load only into that save, to the hub, and stays there: for `ck3.py core rowcheck`

Needs the game at the main menu and MUTED (it refuses otherwise): it presses keys inside the game. It presses Enter
only on a row it has just read back, and it never presses Start, Continue, a save or a server. The readings and
snapshots hold the game's text and this machine's saves, so they live in the install folder (CK3ACCESS_DIR/walk,
CK3ACCESS_DIR/snapshots), never in the repo."""
import difflib, os, re, shutil, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ck3
import replay

FOLDER = os.path.join(ck3.DEST, "walk")
PAUSE = 0.15        # after a key: the game needs a tick or two to act on it
HOME = "main_menu"

# (name, the main menu row that opens it, the screen it must bring up, what to do inside it)
#   tabs: also read every tab of the stop of that name, then go back to the one that was chosen
#   through: a prompt the game may put up first (once a session): read it too, then Escape, which closes only it
#   mask: stops whose rows are not this machine's to predict (other people's servers): only their presence is kept
SCREENS = [
    ("new_game", "New Game", "new_game", {"through": "tutorial_prompt"}),
    ("load_game", "Load", "load_game", {}),
    ("host_game", "Host Game", "host_game", {"tabs": "tabs"}),
    ("join_game", "Join Game", "join_game", {"mask": ["games"]}),
    ("achievements", "Achievements", "achievements", {}),
    ("encyclopedia", "Encyclopedia", "encyclopedia", {}),
    ("credits", "Credits", "credits", {}),
    ("account", "Account", "account", {}),
    ("settings", "Settings", "settings", {"tabs": "tabs"}),
    ("game_rules", "Game Rules", "game_rules", {}),
]


# The in-game walk: the fixed save it loads, and its scenarios. Each is (name, steps, the screen they must bring up,
# steps that close it again); after them, Escape is pressed until the hub is back, unless the closing steps are
# ["stay"] (the next scenario goes on from this one's window: the siege after the battle, whose window shows only
# while the army stays selected). A step is one of:
#   "key K"             a key pressed in the game, as `ck3.py key` does ("f1", "ctrl+a", "1")
#   "console C"         a console command (the `console` probe; dev runs are in debug mode): what makes a state
#                       the save does not have (an event fired, a toast sent). Undone by leaving without saving.
#   "enter LABEL@STOP"  Enter on the row of that label (in that Tab-stop), after reading back that focus is on it
#   "last STOP [KEY]"   Enter (or KEY: backspace for a person's interactions) on the last row of that Tab-stop, after
#                       reading back that focus is on it
#   "row LABEL@STOP"    Enter on the button of that label in the row of buttons that starts the stop (Home, then
#                       Right, each landing read back)
#   "focus LABEL@STOP"  focus on the row of that label, for a key after it (backspace: a person's interactions)
#   "type TEXT"         the text typed into the field being edited
#   "wait SCREEN"       until the mod's current screen is that one
#   "until SCREEN"      the game running (unpaused by the steps before): until the mod's current screen is that one,
#                       then paused at once; an event on the way is answered with its first option and a toast
#                       dismissed (game time passes: the events differ with what the scenarios before did)
#   "past SCREEN"       "wait SCREEN", skipping an advice lesson that comes first (a lesson shows once per profile:
#                       the travel planner's on a profile that has not skipped it)
#   "stop STOP"         until the mod's current screen has that Tab-stop (a panel inside a window: the county's
#                       district panel)
#   "menu"              Escape until the in-game menu shows (again when the game took a press to finish closing the
#                       last scenario's window)
WALK_SAVE = "ck3access_walk"
# the Declare War window on Earl Muiredach of Desmond, through the Realm window, the player's character, the Petty
# Kingdom's title, Desmond's title and the Earl's interactions
DECLARE_WAR = ["key f2", "wait realm", "enter Petty Kingdom of Munster@realm", "wait character_window",
               "enter Petty Kingdom of Munster@realm", "wait title_view", "enter Earldom of Desmond@vassals",
               "focus Earl Muiredach mac Carthach of Desmond@holder", "key backspace", "wait interaction_menu",
               "enter Declare War", "wait declare_war"]
PLAN_PILGRIMAGE = ["enter Activities@screens", "wait surface:windows_layer/activity_list", "enter Pilgrimage@rows",
                   "wait surface:middle/activity_list_detail_host", "enter Plan Pilgrimage@rows",
                   "wait activity_planner"]
DISCARD_PLAN = ["key escape", "wait dialog:basic_confirmation_popup", "enter Confirm"]
FEAST_GUESTS = ["enter Activities@screens", "wait surface:windows_layer/activity_list", "enter Feast@rows",
                "wait surface:middle/activity_list_detail_host", "enter Plan Feast@rows", "wait activity_planner",
                "enter Confirm@rows", "stop map", "enter You hold a Feast in Thomond@map", "focus Travel@rows",
                "enter Other Guests (19)@rows", "wait activity_guests"]
INGAME = [
    # the hub's Map stop a level up from the capital barony: its county, the baronies under it and its neighbours
    ("game.map_county", ["key tab", "key pageup"], "hub", []),
    # up to the duchy (Munster) and by the geography tree to its world region (Britannia)
    ("game.map_world", ["key pageup", "key shift+pageup"], "hub", []),
    # back down to the capital barony, onto the sea zone that is its last neighbour (Galway Bay), up to its sea region
    ("game.map_sea", ["key pagedown", "key pagedown", "key pagedown", "key end", "key enter", "key pageup"], "hub", []),
    # F12 in the hub's Map stop: the settings on the Map tab, at the main map's items (mod_settings.h)
    ("game.map_settings", ["key tab", "key f12"], "mod_settings", []),
    ("game.alerts", ["key ctrl+a"], "mod.alerts", []),
    ("game.messages", ["key ctrl+m"], "mod.messages", []),
    ("game.resources", ["key ctrl+r"], "mod.resources", []),
    ("game.in_progress", ["key ctrl+w"], "mod.in_progress", []),
    ("game.character_window", ["key f1"], "character_window", []),
    # the window with the player's memories open as its last stop
    ("game.character_memories", ["key f1", "wait character_window", "enter See the Memories of this character@actions"],
     "character_window", []),
    # another character's window: the last of the player's family (a sibling in this save)
    ("game.relative_window", ["key f1", "wait character_window", "last tabs"], "character_window", []),
    # a character event with five options (the game's own test event; choosing one is undone with the rest)
    ("game.event", ["console event debug.0002"], "event:character_event", ["key 1", "last options"]),
    ("game.toast", ["console effect send_interface_toast = { title = ck3access_walk_toast desc = ck3access_walk_desc }"],
     "mod.toast", []),
    ("game.message_popup", ["console effect send_interface_message = { type = event_generic_neutral "
                            "message_filter_type = custom_message title = ck3access_walk_popup desc = ck3access_walk_desc }"],
     "message_popup", []),
    # an advice lesson with no condition of its own. Escape does not close it; Read Later does, and leaves it
    # unfinished (Skip Lesson would mark it done in the player's tutorial.txt, and it would never show again)
    ("game.tutorial", ["console effect start_tutorial_lesson = reactive_advice_tooltip_modes"],
     "tutorial", ["enter Read Later@lesson"]),
    # the lists of characters as tables, in the character window's tabs
    ("game.courtiers", ["key f1", "wait character_window", "row Courtiers@tabs"], "character_window", []),
    ("game.subjects", ["key f1", "wait character_window", "row Subjects@tabs"], "character_window", []),
    # a person's interactions: Backspace on the last of the family (a sibling in this save)
    ("game.interaction_menu", ["key f1", "wait character_window", "last tabs backspace"], "interaction_menu", []),
    # an interaction's window, for the vassal Earl of Ormond (the first of the Subjects table): Send Gift (effects on
    # both, the answer), Imprison (the effects' tabs, a check box) and the debug Set Relationship (twenty round options)
    ("game.interaction_window", ["key f1", "wait character_window", "row Subjects@tabs"] + ["key down"] * 6 +
     ["key backspace", "wait interaction_menu", "enter Send Gift@interactions"], "interaction_window", []),
    ("game.interaction_imprison", ["key f1", "wait character_window", "row Subjects@tabs"] + ["key down"] * 6 +
     ["key backspace", "wait interaction_menu", "enter Imprison@interactions"], "interaction_window", []),
    ("game.interaction_radio", ["key f1", "wait character_window", "row Subjects@tabs"] + ["key down"] * 6 +
     ["key backspace", "wait interaction_menu", "enter Set Relationship@interactions"], "interaction_window", []),
    # the decisions (F9), one decision's window (Take Confession: no choice to make, possible), the great projects
    # tab last (the window keeps its tab while the game runs)
    ("game.decisions", ["key f9"], "decisions", []),
    ("game.decision_detail", ["key f9", "wait decisions", "enter Take Confession@decisions"], "decision_detail", []),
    ("game.great_projects", ["key f9", "wait decisions", "enter Great Projects@tabs"], "decisions", []),
    # the lifestyle window from the character window: Choose Lifestyle (the walk save's ruler has no focus), then
    # Diplomacy's page (perks taken and not, three trees)
    ("game.lifestyle", ["key f1", "wait character_window", "enter Lifestyle: None@actions"], "lifestyle", []),
    ("game.lifestyle_page", ["key f1", "wait character_window", "enter Lifestyle: None@actions", "wait lifestyle",
                             "enter Diplomacy@lifestyles"], "lifestyle", []),
    # the realm window (F2), each of its tabs (the window keeps its tab: each scenario picks its own)
    ("game.realm", ["key f2", "wait realm", "enter Domain@tabs"], "realm", []),
    ("game.realm_subjects", ["key f2", "wait realm", "enter Subjects@tabs"], "realm", []),
    ("game.realm_laws", ["key f2", "wait realm", "enter Laws@tabs"], "realm", []),
    # the succession law's window, and another law picked in it (not passed: Change law is not pressed)
    ("game.law_change", ["key f2", "wait realm", "enter Laws@tabs", "enter Succession Law: Confederate Partition@body",
                         "wait law_change"], "law_change", []),
    ("game.law_change_pick", ["key f2", "wait realm", "enter Laws@tabs",
                              "enter Succession Law: Confederate Partition@body", "wait law_change",
                              "enter Primogeniture@laws"], "law_change", []),
    ("game.realm_succession", ["key f2", "wait realm", "enter Succession@tabs"], "realm", []),
    # the council (F4): six seats, their tasks
    ("game.council", ["key f4"], "council", []),
    # the Faith window (Alt+R), each tab (the window keeps its tab)
    ("game.faith", ["key alt+r", "wait faith", "enter Beliefs@tabs"], "faith", []),
    ("game.faith_orders", ["key alt+r", "wait faith", "enter Holy Orders@tabs"], "faith", []),
    ("game.faith_sites", ["key alt+r", "wait faith", "enter Holy Sites@tabs"], "faith", []),
    # Arrange Marriage (Find Spouse in the player's character window): the candidates; one picked (the offer, not sent)
    ("game.marriage", ["key f1", "wait character_window", "enter Find Spouse", "wait marriage"], "marriage", []),
    ("game.marriage_offer", ["key f1", "wait character_window", "enter Find Spouse", "wait marriage",
                             "enter Eadhild Onlafsdohtor of Worcester@list", "focus Send Proposal@offer"], "marriage",
     ["enter Clear Character@people"]),
    # a holy site's window (View Holy Site on the first, Rome), and its inventory of artifacts to enshrine
    ("game.holy_site", ["key alt+r", "wait faith", "enter Holy Sites@tabs", "enter View Holy Site@tab",
                        "wait holy_site"], "holy_site", []),
    ("game.holy_site_inventory", ["key alt+r", "wait faith", "enter Holy Sites@tabs", "enter View Holy Site@tab",
                                  "wait holy_site", "enter Enshrinable Artifacts, 0@site"], "holy_site", []),
    # the Culture window (Alt+T), each tab (the window keeps its tab)
    ("game.culture", ["key alt+t", "wait culture", "enter Traditions and Pillars@tabs"], "culture", []),
    ("game.culture_innovations", ["key alt+t", "wait culture", "enter Innovations (Early Medieval)@tabs"], "culture", []),
    # the reform's pickers beside the culture window (the player is the Irish culture's head): Establish Tradition,
    # Astute Diplomats selected (nothing established), and Replace Ethos (the first replace button, Ceremonious's)
    ("game.add_tradition", ["key alt+t", "wait culture", "enter Reform Irish", "enter Establish New Tradition@tab",
                            "wait add_tradition", "enter Astute Diplomats, Prestige 2000, 13 years@pick"],
     "add_tradition", []),
    ("game.replace_pillar", ["key alt+t", "wait culture", "enter Reform Irish", "enter Click to replace@tab",
                             "wait replace_pillar"], "replace_pillar", []),
    # Modify Vassal Contract on the player's marshal (his interactions from the Subjects tab), and a proposal (High
    # taxes: the result's effects shown)
    ("game.subject_contract", ["key f1", "wait character_window", "row Subjects@tabs",
                               "focus Earl Rögnvaldr II Sigtryggrsson of Ormond", "key backspace",
                               "wait interaction_menu", "enter Modify Vassal Contract@interactions",
                               "wait subject_contract"], "subject_contract", []),
    ("game.subject_contract_proposal", ["key f1", "wait character_window", "row Subjects@tabs",
                                        "focus Earl Rögnvaldr II Sigtryggrsson of Ormond", "key backspace",
                                        "wait interaction_menu", "enter Modify Vassal Contract@interactions",
                                        "wait subject_contract", "enter High@contract"], "subject_contract", []),
    # the House window (the player's house, from their character window), each tab (the window keeps its tab)
    ("game.dynasty_house", ["key f1", "wait character_window", "enter House Briain", "wait dynasty_house",
                            "enter Dynasty@tabs"], "dynasty_house", []),
    ("game.dynasty_house_relations", ["key f1", "wait character_window", "enter House Briain", "wait dynasty_house",
                                      "enter House Relations, 0@tabs"], "dynasty_house", []),
    # the dynasty's houses (2 Houses on the Dynasty tab: a panel of the House window, focus in it)
    ("game.dynasty_houses", ["key f1", "wait character_window", "enter House Briain", "wait dynasty_house",
                             "enter Dynasty@tabs", "enter 2 Houses@tab", "focus Houses@houses"], "dynasty_house", []),
    # the dynasty's legacies (Open Legacies on the House window's Dynasty tab)
    ("game.dynasty_legacy", ["key f1", "wait character_window", "enter House Briain", "wait dynasty_house",
                             "enter Dynasty@tabs", "enter Open Legacies@tab", "wait dynasty_legacy"],
     "dynasty_legacy", []),
    ("game.dynasty_tree", ["key f1", "wait character_window", "enter House Briain", "wait dynasty_house",
                           "enter Dynasty@tabs", "enter Open Dynasty Tree@tab", "wait dynasty_tree",
                           "focus Petty King Murchad mac Donnchad of Munster@tree"], "dynasty_tree", []),
    # a council seat's candidates (Enter on a seat's Appoint): the councillor, then the list with each one's Assign
    ("game.potential_councillor", ["key f4", "wait council", "enter Appoint a Chancellor@council",
                                   "wait potential_councillor"], "potential_councillor", []),
    # the court (F6): its three tabs (the window keeps its tab), then a physician appointed (the walk save has none)
    # and the court read with a position filled (its hover buttons shown by the mod)
    ("game.court", ["key f6", "wait court", "enter Court Positions@tabs"], "court", []),
    ("game.court_courtiers", ["key f6", "wait court", "enter Your Courtiers@tabs"], "court", []),
    ("game.court_prisoners", ["key f6", "wait court", "enter Prisoners@tabs"], "court", []),
    ("game.court_appoint", ["key f6", "wait court", "enter Court Positions@tabs", "enter Personal Physician@court",
                            "wait court_appoint"], "court_appoint", []),
    ("game.court_appoint_picked", ["key f6", "wait court", "enter Court Positions@tabs",
                                   "enter Personal Physician@court", "wait court_appoint",
                                   "enter Lorcán ua Ceannéidigh@candidates"], "court_appoint", []),
    ("game.court_appointed", ["key f6", "wait court", "enter Court Positions@tabs", "enter Personal Physician@court",
                              "wait court_appoint", "enter Lorcán ua Ceannéidigh@candidates",
                              "enter Appoint@appoint", "wait court"], "court", []),
    # the intrigue window (F7), each tab (the window keeps its tab)
    ("game.intrigue", ["key f7", "wait intrigue", "enter Schemes@tabs"], "intrigue", []),
    ("game.intrigue_hooks", ["key f7", "wait intrigue", "enter Hooks and Secrets@tabs"], "intrigue", []),
    ("game.intrigue_puppets", ["key f7", "wait intrigue", "enter Puppets@tabs"], "intrigue", []),
    # the military window (F3): Your Armies, then Mercenaries (the window keeps its tab)
    ("game.military", ["key f3", "wait military", "enter Your Armies@tabs"], "military", []),
    # Create Men-at-Arms Regiment (from Your Armies), and Pikemen picked (what they are, the confirm)
    ("game.men_at_arms_types", ["key f3", "wait military", "enter Your Armies@tabs",
                                "enter Create Men-at-Arms Regiment@armies", "wait men_at_arms_types"],
     "men_at_arms_types", []),
    ("game.men_at_arms_picked", ["key f3", "wait military", "enter Your Armies@tabs",
                                 "enter Create Men-at-Arms Regiment@armies", "wait men_at_arms_types",
                                 "enter Pikemen, Gold 25@types"], "men_at_arms_types", []),
    ("game.military_mercenaries", ["key f3", "wait military", "enter Mercenaries@tabs"], "military", []),
    # the levies and a regiment of men-at-arms (Enter on their rows in Your Armies)
    ("game.levy", ["key f3", "wait military", "enter Your Armies@tabs", "enter Levies@armies", "wait levy"],
     "levy", []),
    # the inventory (Inventory in the character window) with a sword made by the game's debug event, then with the
    # sword equipped (the walk save has no artifacts; the sword's name is the game's random pick: reached by keys,
    # the first artifact after the eight kind tabs, the sort order and the sort)
    ("game.inventory", ["console event debug.0301", "wait event:character_event", "enter So soft! So smooth!@options",
                        "key f1", "wait character_window", "enter Inventory@actions", "wait inventory"],
     "inventory", []),
    ("game.inventory_equipped", ["console event debug.0301", "wait event:character_event",
                                 "enter So soft! So smooth!@options", "key f1", "wait character_window",
                                 "enter Inventory@actions", "wait inventory", "key tab"] + ["key down"] * 10 +
                                ["key enter"],
     "inventory", []),
    # the knights (Knights and Accolades in Your Armies), then with its Permissions panel open
    ("game.knights", ["key f3", "wait military", "enter Your Armies@tabs", "enter Knights and Accolades@armies",
                      "wait knights"], "knights", []),
    ("game.knights_permissions", ["key f3", "wait military", "enter Your Armies@tabs",
                                  "enter Knights and Accolades@armies", "wait knights", "enter Permissions@knights",
                                  "focus Knight Permissions@permissions"], "knights", []),
    ("game.men_at_arms", ["key f3", "wait military", "enter Your Armies@tabs", "enter Light Footmen@armies",
                          "wait men_at_arms"], "men_at_arms", []),
    # a rally point (its row in Your Armies)
    ("game.rally_point", ["key f3", "wait military", "enter Your Armies@tabs", "enter Rally Point in Thomond@armies",
                          "wait rally_point"], "rally_point", []),
    # the travel planner: Visit a Silk Road Market toward Tabriz (Gold 30), its lesson skipped if it comes, Make Haste
    # chosen in the first option's slot (the second left empty); Escape leaves the plan undone
    ("game.travel_planner", ["key f9", "wait decisions", "enter Visit a Silk Road Market@decisions",
                             "wait decision_detail", "enter Bazaar of Tabriz (Pharmacopoeia)@choice",
                             "enter The Silk Road Awaits!@actions", "enter What riches will I find?@actions",
                             "past travel_planner",
                             "enter Select Travel Option@travel",
                             "wait surface:middle/travel_option_selection_window", "enter Make Haste, No Cost@rows",
                             "key escape", "wait travel_planner"], "travel_planner", []),
    # the activity planner (Activities in the hub, Pilgrimage, Plan Pilgrimage): its kinds (Pious, chosen at first,
    # and Worldly); its place on the map (Confirm), with the one Holy Site offered; Canterbury picked (from the list
    # of places offered, then its pick row) and the options page. Escape asks to discard the plan: Confirm.
    ("game.activity_planner_kind", PLAN_PILGRIMAGE, "activity_planner", DISCARD_PLAN),
    ("game.activity_planner_place", PLAN_PILGRIMAGE + ["enter Confirm@rows", "stop map"], "activity_planner",
     DISCARD_PLAN),
    ("game.activity_planner_options", PLAN_PILGRIMAGE + ["enter Confirm@rows", "stop map",
                                                         "enter Bishopric of Canterbury@map",
                                                         "enter You start a Pilgrimage to Canterbury@map",
                                                         "focus Travel@rows"], "activity_planner", DISCARD_PLAN),
    # its intent (Reflection on the options page): Cancel, then discard the plan
    ("game.activity_intent", PLAN_PILGRIMAGE + ["enter Confirm@rows", "stop map", "enter Bishopric of Canterbury@map",
                                                "enter You start a Pilgrimage to Canterbury@map", "focus Travel@rows",
                                                "enter Reflection@rows", "wait activity_intent"], "activity_intent",
     ["enter Cancel@window", "wait activity_planner"] + DISCARD_PLAN),
    # a feast's guest list (Other Guests on its options page), then choosing its Honorary Guest (Enter on the empty
    # slot: the list becomes the candidates, each with Select)
    ("game.activity_guests", FEAST_GUESTS, "activity_guests", ["key escape", "wait activity_planner"] + DISCARD_PLAN),
    ("game.activity_guests_honorary", FEAST_GUESTS + ["enter Honorary Guest@window",
                                                      "focus Toggle Filters@guests"],
     "activity_guests", ["key escape", "wait activity_planner"] + DISCARD_PLAN),
    # the ledger (Shift+F1): a list of two lines an entry (the wars), one with numbers under no heading (the
    # counties), one whose numbers are named by their own tooltips (the holdings), one of a single line (the
    # artifacts), the characters (the window keeps its tab), then the filters open
    ("game.ledger", ["key shift+f1", "wait ledger", "enter Ongoing Wars@tabs"], "ledger", []),
    ("game.ledger_characters", ["key shift+f1", "wait ledger", "enter Characters@tabs"], "ledger", []),
    ("game.ledger_counties", ["key shift+f1", "wait ledger", "enter Counties@tabs"], "ledger", []),
    ("game.ledger_holdings", ["key shift+f1", "wait ledger", "enter Holdings@tabs"], "ledger", []),
    ("game.ledger_artifacts", ["key shift+f1", "wait ledger", "enter Artifacts@tabs"], "ledger", []),
    ("game.ledger_filters", ["key shift+f1", "wait ledger", "enter Ongoing Wars@tabs", "enter Toggle Filters@tools",
                             "focus Close@filters"], "ledger", ["enter Close@filters"]),
    # the Trade window (F5): its routes and markets; its client merchants (the window keeps its tab)
    ("game.trade", ["key f5", "wait trade", "enter Trade Routes@window"], "trade", []),
    ("game.trade_clients", ["key f5", "wait trade", "enter Client Merchants@window"], "trade", []),
    # Personal Beliefs (Ctrl+Alt+R): the tenets; a tenet being swapped (the list to pick from; Escape stops picking);
    # the Doctrines tab (Tenets again after, as the window keeps its tab)
    ("game.personal_beliefs", ["key ctrl+alt+r", "wait personal_beliefs"], "personal_beliefs", []),
    ("game.personal_beliefs_swap", ["key ctrl+alt+r", "wait personal_beliefs", "enter Swap Personal Tenet@beliefs"],
     "personal_beliefs", []),
    ("game.personal_beliefs_doctrines", ["key ctrl+alt+r", "wait personal_beliefs", "enter Doctrines@tenets"],
     "personal_beliefs", ["enter Tenets@tenets"]),
    # a market (from the Realm window's Domain): a good picked and its holdings' needs; a good's buyers and the panel
    # of its traders; the panel of the market's profit routes (the window keeps the good picked and its tab)
    ("game.trade_market", ["key f2", "wait realm", "enter Domain@tabs", "enter The Munsterian Market@body",
                           "wait trade_market", "enter Cattle Surplus: 51.5@goods", "enter Needs@good"],
     "trade_market", []),
    ("game.trade_market_traders", ["key f2", "wait realm", "enter Domain@tabs", "enter The Munsterian Market@body",
                                   "wait trade_market", "enter Fish Surplus: 188.9@goods", "enter Buying@good",
                                   "enter 1 Profit Route Owner buying Fish@good", "focus Close@panel"],
     "trade_market", ["enter Close@panel"]),
    ("game.trade_market_routes", ["key f2", "wait realm", "enter Domain@tabs", "enter The Munsterian Market@body",
                                  "wait trade_market", "enter Cattle Surplus: 51.5@goods", "enter Needs@good",
                                  "enter 5 Profit Routes@market", "focus Close@panel"],
     "trade_market", ["enter Close@panel"]),
    # the message settings (Ctrl+Shift+M), each tab (the window keeps its tab); the log with the messages of the
    # message sent about the player (the walk save's log is empty; the message comes as a toast first)
    ("game.message_settings", ["key ctrl+shift+m", "wait message_settings", "enter Settings@window"],
     "message_settings", []),
    ("game.message_log", ["console effect send_interface_message = { type = event_generic_neutral "
                          "title = ck3access_walk_toast desc = ck3access_walk_desc left_icon = root }",
                          "wait mod.toast", "key escape", "wait hub", "key ctrl+shift+m", "wait message_settings",
                          "enter Message Log@window"],
     "message_settings", []),
    # a title (the player's primary title, from their character window, opened from the Realm window)
    ("game.title_view", ["key f2", "wait realm", "enter Petty Kingdom of Munster@realm",
                         "wait character_window", "enter Petty Kingdom of Munster@realm", "wait title_view"], "title_view", []),
    # the title's holders (Title History on its view)
    ("game.title_history", ["key f2", "wait realm", "enter Petty Kingdom of Munster@realm", "wait character_window",
                            "enter Petty Kingdom of Munster@realm", "wait title_view", "enter Title History@title",
                            "wait title_history"], "title_history", []),
    # a county (the capital barony's link in its title's window) and its second holding, an empty one
    ("game.holding_view", ["key f2", "wait realm", "enter Petty Kingdom of Munster@realm", "wait character_window",
                           "enter Petty Kingdom of Munster@realm", "wait title_view", "enter Earldom of Thomond@vassals",
                           "enter Luimneach@title", "wait holding_view"], "holding_view", []),
    ("game.holding_empty", ["key f2", "wait realm", "enter Petty Kingdom of Munster@realm", "wait character_window",
                            "enter Petty Kingdom of Munster@realm", "wait title_view", "enter Earldom of Thomond@vassals",
                            "enter Luimneach@title", "wait holding_view", "enter Holding 2@holdings"], "holding_view", []),
    # a district's panel (its buildings and their upgrades), and an empty slot's (Construct New District)
    ("game.holding_district", ["key f2", "wait realm", "enter Petty Kingdom of Munster@realm", "wait character_window",
                               "enter Petty Kingdom of Munster@realm", "wait title_view",
                               "enter Earldom of Thomond@vassals", "enter Luimneach@title", "wait holding_view",
                               "enter Villages District@holding", "stop panel"], "holding_view", []),
    ("game.holding_construct", ["key f2", "wait realm", "enter Petty Kingdom of Munster@realm", "wait character_window",
                                "enter Petty Kingdom of Munster@realm", "wait title_view",
                                "enter Earldom of Thomond@vassals", "enter Luimneach@title", "wait holding_view",
                                "enter Empty District Slot@holding", "stop panel"], "holding_view", []),
    # the castle's own district (the holding stop's last row), then Construct New Building
    ("game.holding_building", ["key f2", "wait realm", "enter Petty Kingdom of Munster@realm", "wait character_window",
                               "enter Petty Kingdom of Munster@realm", "wait title_view",
                               "enter Earldom of Thomond@vassals", "enter Luimneach@title", "wait holding_view",
                               "last holding", "stop panel", "enter Construct New Building@panel"], "holding_view", []),
    # the in-game menu and what it opens (never Open for Multiplayer: it puts the game online)
    ("game.pause_menu", ["menu"], "pause_menu", []),
    ("game.save_game", ["menu", "enter Save Game@menu"], "save_game", []),
    ("game.load_game", ["menu", "enter Load Game@menu"], "load_game_ingame", []),
    ("game.lobby", ["menu", "enter Switch Character@menu"], "lobby", []),
    # a letter (the game's test letter, one option)
    ("game.letter_event", ["console event debug.1004"], "event:letter_event", ["key 1", "last options"]),
    # a list's filter window, a dialog over the character window
    ("game.filters", ["key f1", "wait character_window", "row Courtiers@tabs", "enter Toggle Filters@tabs"],
     "character_filters", []),
    # Declare War on Earl Muiredach of Desmond (whose county is de jure the player's duchy's), from his title's window;
    # then the casus belli chosen; then the war declared and its window opened from In progress, Enforce Demands
    # chosen. Before the armies are raised (raised armies forbid declaring a war); the war stays until the walk leaves
    # without saving.
] + [(name, DECLARE_WAR + more, screen, []) for name, more, screen in (
    ("game.declare_war", [], "declare_war"),
    ("game.declare_war_cb", ["enter Seize the Earldom of Desmond (De Jure)@casus_belli"], "declare_war"),
    ("game.war_overview", ["enter Seize the Earldom of Desmond (De Jure)@casus_belli", "enter Declare War@declare",
                           "wait mod.toast", "key escape", "wait hub", "key ctrl+w",
                           "enter Munsterian De Jure War for the Earldom of Desmond", "wait war_overview"],
     "war_overview"),
)] + [
    ("game.war_overview_terms", ["key ctrl+w", "enter Munsterian De Jure War for the Earldom of Desmond",
                                 "wait war_overview", "enter Enforce Demands@peace"], "war_overview", []),
    # Find Title (V, with Ctrl), "munster" typed: the matches listed (the focus step waits for them)
    ("game.find_title", ["key ctrl+v", "wait find_title", "enter Find Title@search", "type munster", "key tab",
                         "focus Petty Kingdom of Munster@titles"], "find_title", []),
    # the army window with the map as its last Tab-stop, on the army's barony with March here: armies raised from the
    # Military window (last: the raised army stays until the walk leaves without saving)
    ("game.army_window", ["key f3", "wait military", "enter Your Armies@tabs", "enter Raise All Armies@military"],
     "army_window", []),
    # a small dialog (CGameDialog, found by the game's own list of them): Disband Army on the army just raised (the walk
    # leaves without saving; Escape is the dialog's Cancel)
    ("game.dialog", ["key f3", "wait military", "enter Your Armies@tabs", "enter Raise All Armies@military",
                     "wait army_window", "enter Disband Army@rows"], "dialog:basic_confirmation_popup", []),
    # Grant Titles for a courtier (Toirdelbach, the third of the Courtiers table), its map open on the capital barony
    ("game.grant_titles", ["key f1", "wait character_window", "row Courtiers@tabs"] + ["key down"] * 7 +
     ["key backspace", "wait interaction_menu", "enter Grant Titles@interactions"], "grant_titles", []),
    # Revoke Title from the vassal Earl of Ormond (the first of the Subjects table); the law it needs is given by
    # console, and goes with the rest when the walk leaves without saving
    ("game.revoke_title", ["console effect add_realm_law_skip_effects = crown_authority_1", "key f1",
                           "wait character_window", "row Subjects@tabs"] + ["key down"] * 6 +
     ["key backspace", "wait interaction_menu", "enter Revoke Title@interactions"], "revoke_title", []),
    # a battle, then a siege (last: game time passes). The armies raised above disbanded (raised again, an army still
    # raised leaves the window on a new empty one, which ends when it has gathered), the war declared above and the
    # army raised afresh, it marches on
    # Tralee, Desmond's capital, the game unpaused at its fastest: Desmond's army meets it there (the game opens the
    # battle's window, about a second in), then the army besieges the fort (the siege's window, about two seconds
    # later). Each is paused as soon as it shows ("until"); the numbers differ from walk to walk.
    ("game.combat", ["key f3", "wait military", "enter Your Armies@tabs", "enter Disband All@military",
                     "wait dialog:basic_confirmation_popup", "enter Disband All", "wait military",
                     "enter Raise All Armies@military",
                     "wait army_window", "enter Barony of Tralee@map", "enter March here@map", "key shift+5",
                     "key shift+space", "until combat"], "combat", ["stay"]),
    ("game.siege", ["key shift+space", "until siege"], "siege", []),
    # the battle's result, from its item in Alerts ("Victory!"), its Details open (each side's regiments)
    ("game.battle_summary", ["key ctrl+a", "wait mod.alerts", "enter Victory!@alerts", "wait battle_summary",
                             "enter Details@battle"], "battle_summary", []),
    # the war's end: the siege going on, Desmond gives in some seconds later (Victory)
    ("game.war_results", ["key shift+space", "until war_results"], "war_results", []),
]
# The front end's screens reached by more than a row of the main menu: (name, steps, screen), read after SCREENS.
FRONT = [
    # F12 at the main menu: the mod's settings on their first tab
    ("mod_settings", ["key f12"], "mod_settings"),
    ("dlc_list", ["enter New Game", "wait new_game", "enter Show Full DLC List@dlc"], "dlc_list"),
    # Game Rules' Save Preset (left with Escape: nothing is saved)
    ("game_rules_preset", ["enter Game Rules", "wait game_rules", "enter Save@options:0"], "game_rules_preset"),
]


class Stop(Exception):
    pass


def current():
    for line in ck3.core("screens").splitlines():
        if line.startswith("current: "):
            return line[len("current: "):].split(";")[0]
    return ""


def rows():
    """The screen as (stop, focused, text) for every row."""
    out, stop = [], ""
    for line in ck3.core("nav").splitlines():
        if line.startswith("-- stop "):
            stop = line[len("-- stop "):]
        elif line[:2] in ("> ", "  "):
            out.append((stop, line.startswith(">"), line[2:]))
    return out


def is_row(text, label):
    # the label whole, or its first part (up to a comma, or the end of a sentence: a pick row's first line)
    return text == label or text.startswith(label + ",") or text.startswith(label + ". ")


def press(key):
    if "pushed" not in ck3.core("key", key):
        raise Stop(f"the key {key} was not taken")
    time.sleep(PAUSE)


def wait(what, test, seconds=8):
    deadline = time.time() + seconds * (5 if ck3.WIN else 1)   # the VM reads the saves over a shared folder
    while time.time() < deadline:
        if test():
            return
        time.sleep(0.2)
    raise Stop(f"gave up waiting for {what}; the mod's current screen is {current()!r}")


def focus(label, stop=None):
    """Moves focus to the row with this label (in this stop, when given) with Tab and the arrows, reading the screen
    back after every key."""
    missing = 0
    for _ in range(160):
        r = rows()
        at = next((i for i, x in enumerate(r) if x[1]), None)
        want = next((i for i, x in enumerate(r) if is_row(x[2], label) and (stop is None or x[0] == stop)), None)
        if want is None:
            # a screen that has just come up may not have all its rows yet (the main menu fades in, and lists its
            # saves again each time): give it a few seconds before calling the row missing
            # (and the main menu has no rows while the game reads its saves, which takes the VM half a minute or more)
            if "not read yet" not in ck3.core("frontend"):
                missing += 1
            if missing > 20:
                raise Stop(f"no row {label!r} on {current()!r}")
            time.sleep(0.5)
            continue
        if at == want:
            return
        if at is None or r[at][0] != r[want][0]:
            press("tab")
        else:
            press("down" if want > at else "up")
    raise Stop(f"could not reach the row {label!r}")


def activate(label, stop=None):
    """Enter on a row, only after reading back that focus is on it."""
    focus(label, stop)
    focused = next((x[2] for x in rows() if x[1]), "")
    if not is_row(focused, label):
        raise Stop(f"focus is on {focused!r}, not on {label!r}: not pressing Enter")
    press("enter")


def reading(mask=()):
    """The screen's reading once it has stood still for two looks."""
    last = None
    for _ in range(12):
        now = ck3.core("nav", "contexts")
        if now == last:
            break
        last = now
        time.sleep(0.4)
    out, hidden = [], False
    for line in last.splitlines():
        if line.startswith("-- stop "):
            hidden = line[len("-- stop "):] in mask
            out.append(line + ("   (rows not recorded: not this machine's to predict)" if hidden else ""))
        elif not hidden:
            out.append(line[2:] if line[:2] == "> " else line.lstrip() if line[:2] == "  " and not line.startswith("   ") else line)
    return "\n".join(out) + "\n"


SNAPPED = []   # the snapshots this walk took, for the fidelity check at its end


SCREEN_OF = {}  # the mod's screen each reading was taken on


def take(name, mask=()):
    """The screen's reading (reading()), and a snapshot of it for tools/replay.py under the same name, in
    snapshots/new/ until `record` makes it the replay's."""
    text = reading(mask)
    SCREEN_OF[name] = current()
    if not ck3.WIN:
        answer = ck3.snapshot("new/" + name)
        if not answer.startswith("written"):
            raise Stop(f"no snapshot of {name}: {answer.strip()}")
        SNAPPED.append(name)
    return text


def go_home():
    for _ in range(4):
        if current() == HOME:
            return
        press("escape")
        time.sleep(0.6)
    raise Stop(f"Escape did not lead back to the main menu; the mod's current screen is {current()!r}")


def walk(names):
    found = {}
    if current() != HOME:
        raise Stop(f"the game is not at the main menu (the mod's current screen is {current()!r})")
    for name, label, screen, inside in SCREENS:
        if names and name not in names:
            continue
        activate(label)
        through = inside.get("through")
        wait(f"the screen {screen}", lambda: current() in (screen, through))
        if current() == through:
            found[through] = take(through)
            press("escape")
            wait(f"the screen {screen}", lambda: current() == screen)
        mask = inside.get("mask", ())
        found[name] = take(name, mask)
        tabs = inside.get("tabs")
        if tabs:
            labels = [x[2] for x in rows() if x[0] == tabs]
            chosen = next((t for t in labels if ", selected" in t), labels[0] if labels else None)
            for tab in labels:
                tab_name = tab.split(",")[0]
                activate(tab_name, tabs)
                time.sleep(0.4)
                tab_key = f"{name}.{tab_name.lower().replace(' ', '_')}"
                found[tab_key] = take(tab_key, mask)
            if chosen:
                activate(chosen.split(",")[0], tabs)
                time.sleep(0.3)
        go_home()
        time.sleep(0.3)
    for name, steps, screen in FRONT:
        if names and name not in names:
            continue
        for s in steps:
            step(s)
        wait(f"the screen {screen}", lambda: current() == screen)
        found[name] = take(name)
        go_home()
        time.sleep(0.3)
    # The main menu is read LAST: visiting the other screens changes it (the game stops suggesting an achievement
    # once the multiplayer screens have been open), and read first it would differ between a first and a second walk.
    if not names or HOME in names:
        found[HOME] = take(HOME)
    return found


def focus_last(stop):
    """Moves focus to the last row of a Tab-stop: Tab until focus is in it, then End."""
    for _ in range(12):
        at = next((x for x in rows() if x[1]), None)
        if at and at[0] == stop:
            break
        press("tab")
    else:
        raise Stop(f"Tab never reached the stop {stop!r}")
    press("end")
    r = rows()
    last = [x for x in r if x[0] == stop][-1:]
    at = next((x for x in r if x[1]), None)
    if not last or at != last[0]:
        raise Stop(f"End did not reach the last row of {stop!r} (focus is on {at!r})")


def along_row(label, stop):
    """Enter on the button of this label in the row of buttons that starts the Tab-stop (the character window's tabs:
    Down and Up do not move along a row, Right and Left do): Tab to the stop, Home, then Right, reading back each
    time that focus is on a plain button (Right on a slider or a combo box would change its value)."""
    for _ in range(12):
        at = next((x for x in rows() if x[1]), None)
        if at and at[0] == stop:
            break
        press("tab")
    press("home")
    for _ in range(12):
        at = next((x for x in rows() if x[1]), None)
        if not at or at[0] != stop or ", button" not in at[2] or ", slider" in at[2] or ", combo box" in at[2]:
            raise Stop(f"focus left the row of buttons looking for {label!r}: {at!r}")
        if is_row(at[2], label):
            press("enter")
            return
        press("right")
    raise Stop(f"no button {label!r} along the row of {stop!r}")


def step(s):
    kind, _, arg = s.partition(" ")
    if kind == "key":
        press(arg)
    elif kind == "console":
        answer = ck3.probe("console", arg)
        if "succeeded" not in answer:
            raise Stop(f"the console refused {arg!r}: {answer.strip()}")
        time.sleep(0.5)
    elif kind == "enter":
        label, _, stop = arg.partition("@")
        activate(label, stop or None)
    elif kind == "last":
        stop, _, key = arg.partition(" ")
        focus_last(stop)
        press(key or "enter")
    elif kind == "row":
        label, _, stop = arg.partition("@")
        along_row(label, stop)
    elif kind == "focus":
        label, _, stop = arg.partition("@")
        focus(label, stop or None)
    elif kind == "type":
        ck3.core("type", arg)
    elif kind == "wait":
        wait(f"the screen {arg}", lambda: current() == arg)
    elif kind == "stop":
        wait(f"the stop {arg}", lambda: arg in stops(ck3.core("nav", "contexts")))
    elif kind == "until":
        until(arg)
    elif kind == "past":
        # the screen; an advice lesson that comes first (once per profile) skipped on the way
        def there():
            if current() == "tutorial":
                activate("Skip Lesson", "lesson")
            return current() == arg
        wait(f"the screen {arg}", there)
    elif kind == "menu":
        open_menu()
    else:
        raise Stop(f"unknown step {s!r}")


def answer_event():
    """An event showing: its first option that can be taken (an option may be disabled), focused by its number key and
    read back before Enter (again if the key came before the event's options were built)."""
    def options():
        return [(f, t) for st, f, t in rows() if st == "options"]
    for _ in range(5):
        listed = options()
        pick = next((i for i, (f, t) in enumerate(listed) if ", disabled" not in t), None)
        if pick is None or pick > 8:
            time.sleep(0.5)
            continue
        press(str(pick + 1))
        try:
            wait("the event's option focused", lambda: (o := options()) and len(o) > pick and o[pick][0],
                 seconds=2)
            press("enter")
            break
        except Stop:
            pass
        if not current().startswith("event:"):
            break
    else:
        raise Stop(f"no option of the event could be taken; the mod's current screen is {current()!r}")
    time.sleep(PAUSE)


def until(screen, seconds=30):
    # the game running: answer what stops it on the way, pause when the screen comes
    deadline = time.time() + seconds
    seen = []   # the screens on the way, for the message if it never comes
    while time.time() < deadline:
        now = current()
        if not seen or seen[-1] != now:
            seen.append(now)
        if now == screen:
            # paused, unless the game paused itself for it (a war's end): then Shift+Space would run it again
            if "yes" not in ck3.core("paused"):
                press("shift+space")
            return
        if now.startswith("event:"):
            answer_event()
        elif now == "mod.toast":
            press("escape")
            time.sleep(PAUSE)
        time.sleep(0.1)
    raise Stop(f"gave up waiting for the screen {screen} with the game running; the screens on the way: {', '.join(seen)}")


def open_menu():
    """Escape for the in-game menu: again if the game was still closing the last scenario's window and took the
    first press for it (the window gone from the mod's screens, the game's fade not over)."""
    for _ in range(3):
        press("escape")
        try:
            wait("the in-game menu", lambda: current() == "pause_menu", seconds=3)
            return
        except Stop:
            continue
    wait("the in-game menu", lambda: current() == "pause_menu")


def load_walk_save(found=None, names=()):
    """From the main menu, loads the fixed save and waits for the hub. It presses Enter only on rows it has just read
    back. With `found`, the loading screen is read into it."""
    if current() != HOME:
        raise Stop(f"the game is not at the main menu (the mod's current screen is {current()!r})")
    activate("Load")
    wait("the screen load_game", lambda: current() == "load_game")
    activate(WALK_SAVE)
    time.sleep(0.5)
    activate("Load")
    # the loading screen, while the save loads ("Loading", then a tip)
    wait("the loading screen", lambda: current() in ("loading", "hub"), seconds=60)
    if found is not None and current() == "loading" and (not names or "game.loading" in names):
        found["game.loading"] = take("game.loading")
    wait("the game to load (the hub)", lambda: current() == "hub", seconds=240)


def walk_ingame(names):
    """Loads the fixed save from the main menu, sets up and reads each scenario, and goes back to the main menu
    without saving."""
    found = {}
    load_walk_save(found, names)
    time.sleep(2)   # the HUD fills in its panels over a few frames after the date shows
    found["game.hub"] = take("game.hub")
    for name, steps, screen, close in INGAME:
        if names and name not in names:
            continue
        for s in steps:
            step(s)
        wait(f"the screen {screen}", lambda: current() == screen)
        time.sleep(0.5)
        found[name] = take(name)
        if close == ["stay"]:
            continue
        for s in close:
            step(s)
        # Escape until the hub, each press waited out before the next, so none goes on to open the in-game menu.
        for _ in range(6):
            if current() == "hub":
                break
            # an event that came with the game running (after the war's end), not one the scenario showed
            if current().startswith("event:") and any(st.startswith("until ") for st in steps):
                answer_event()
                continue
            press("escape")
            try:
                wait("the hub", lambda: current() == "hub", seconds=2)
            except Stop:
                continue
        wait("the hub", lambda: current() == "hub")
    open_menu()
    activate("Exit Game")
    wait("the exit dialog", lambda: current() != "pause_menu")
    if not names or "game.exit_dialog" in names:
        found["game.exit_dialog"] = take("game.exit_dialog")
    activate("Exit to Main Menu")
    wait("the main menu", lambda: current() == HOME, seconds=120)
    return found


# The multiplayer checksum is on four screens and changes with every game patch: left out of the comparison (it is
# still in what is recorded), so a patch shows only what it changed in the screens themselves.
CHECKSUM = re.compile(r"(Checksum:? \(?)[0-9a-f]{4}\b")
ROLES = ("button", "toggle", "slider", "radio button", "combo box", "tab", "edit", "unlabelled")
EXPECTED = {}   # name -> the screen it must be read on, from SCREENS and INGAME


def steady(text):
    return CHECKSUM.sub(r"\1####", text)


def stops(text):
    return [line[len("-- stop "):].split("   (")[0] for line in text.splitlines() if line.startswith("-- stop ")]


def problems(name, text, recorded, gave_up):
    """What is wrong with a screen's reading, whatever day it is in the game."""
    out = []
    expected = EXPECTED.get(name) or EXPECTED.get(name.split(".")[0])   # a tab's reading: its screen's
    if expected and SCREEN_OF.get(name) != expected:
        out.append(f"read on {SCREEN_OF.get(name)!r}, not {expected!r} (the fallback, or another screen)")
    out += [f"its model gave up: {g}" for g in gave_up if g.split(":")[0] == expected]
    for line in text.splitlines():
        if line.startswith(("-- stop ", "   under:", "   region:")):
            continue
        first = line.strip().split(",")[0].strip()
        if not line.strip() or first in ROLES:
            out.append(f"an unlabelled row: {line.strip()!r}")
    if recorded is not None and stops(text) != stops(recorded):
        out.append(f"its stops are {stops(text)}, recorded {stops(recorded)}")
    return out


def give_ups():
    return [line[len("gave up: "):] for line in ck3.core("screens").splitlines() if line.startswith("gave up: ")]


def promote(names):
    """The new snapshots become the replay's, and the replay's outputs for them are recorded."""
    new = os.path.join(replay.SNAPSHOTS, "new")
    for name in names:
        shutil.move(os.path.join(new, name + ".json"), os.path.join(replay.SNAPSHOTS, name + ".json"))
    os.makedirs(replay.RECORDED, exist_ok=True)
    for name in names:
        for keys in replay.cases_of(name):
            with open(replay.case_file(name, keys), "w") as f:
                f.write(replay.compared_text(replay.run(name, keys)))


def main():
    global FOLDER, PAUSE
    args = sys.argv[1:]
    MAC_FOLDER = FOLDER
    if args[:1] == ["--win"]:       # the game in the Windows VM: its own recorded readings (the Mac's where it has
                                    # none: the VM shares the Mac's saves and settings), and a slower hand
        ck3.WIN = True
        FOLDER = os.path.join(ck3.DEST, "walk-windows")
        PAUSE = 0.6
        args = args[1:]
    if args[:1] == ["load"]:        # only into the walk save, to the hub: for `ck3.py core rowcheck` in a game
        if "MUTED" not in ck3.core("status"):
            sys.exit("THE VOICE IS ON: `ck3.py voice off` first.")
        try:
            load_walk_save()
        except Stop as e:
            sys.exit(f"LOAD STOPPED: {e}")
        print("in the walk save, at the hub")
        return
    ingame = args[:1] == ["ingame"]
    if ingame:
        args = args[1:]
    record = args[:1] == ["record"]
    names = args[1:] if args[:1] in (["only"], ["record"]) else []
    for name, _, screen, _ in SCREENS:
        EXPECTED[name] = screen
    for name, _, screen, _ in INGAME:
        EXPECTED[name] = screen
    for name, _, screen in FRONT:
        EXPECTED[name] = screen
    EXPECTED.update({HOME: HOME, "game.hub": "hub", "game.loading": "loading", "game.exit_dialog": "exit_game",
                     "tutorial_prompt": "tutorial_prompt"})
    state = ck3.core("status")
    if "unreachable" in state:
        sys.exit("the game is not running (or its dev server does not answer): `ck3.py status`")
    if "MUTED" not in state:
        sys.exit("THE VOICE IS ON: the walk presses keys in the game and the user would hear all of it. `ck3.py voice off` first.")
    before = give_ups()
    try:
        found = walk_ingame(names) if ingame else walk(names)
    except Stop as e:
        sys.exit(f"WALK STOPPED: {e}. Nothing was recorded. Look with `ck3.py nav` and `ck3.py shot`.")
    gave_up = give_ups()[len(before):]
    base = os.path.join(FOLDER, "recorded")   # FOLDER is the Windows one after --win
    os.makedirs(base, exist_ok=True)
    failed = changed = 0
    for name, text in found.items():
        path = os.path.join(base, name + ".txt")
        if ck3.WIN and not os.path.isfile(path):   # nothing of its own: the Mac's reading, which it must match
            path = os.path.join(MAC_FOLDER, "recorded", name + ".txt")
        old = open(path).read() if os.path.isfile(path) else None
        wrong = problems(name, text, old, gave_up)
        if wrong:
            failed += 1
            print(f"FAIL  {name}")
            for w in wrong:
                print("        " + w[:300])
        elif old is None:
            print(f"NEW   {name}: no recorded reading (`walk.py record` makes one)")
        elif steady(old) == steady(text):
            print(f"same  {name}")
        else:
            changed += 1
            print(f"words {name}: the same screen, the game's words changed (the replay checks the code)")
            for line in list(difflib.unified_diff(steady(old).splitlines(), steady(text).splitlines(), "recorded", "now", lineterm="", n=0))[2:14]:
                print("        " + line[:200])
    # Each screen was also snapshotted: the replay, with this same code, must read each as the game did.
    unfaithful = 0
    if SNAPPED:
        replay.build()
        unfaithful = replay.fidelity(["new/" + n for n in SNAPPED])
    if record and not failed and not unfaithful:
        for name, text in found.items():
            with open(os.path.join(base, name + ".txt"), "w") as f:
                f.write(text)
        promote(SNAPPED)
        print(f"recorded {len(found)} readings in {base}, and {len(SNAPPED)} snapshots for the replay")
    elif record:
        print("NOTHING RECORDED: fix what failed first")
    print(f"{len(found) - failed} of {len(found)} screens pass" + (f"; {failed} FAIL" if failed else "")
          + (f"; {changed} with changed words" if changed else ""))
    if SNAPPED:
        print(f"{len(SNAPPED) - unfaithful} of {len(SNAPPED)} snapshots replay as the game read them")
    sys.exit(1 if failed or unfaithful else 0)


if __name__ == "__main__":
    main()
