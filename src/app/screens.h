#pragma once
// The modelled screens. Each one claims its surface from the generic fallback (surface_screen.h) and registers
// itself. One .cpp per window, each with its own register function, all called from register_screens().
#include "core/screen.h"

namespace ck3::app {

void register_screens(core::ScreenManager& screens);   // every modelled screen (screens.cpp)

void register_main_menu(core::ScreenManager& screens);   // main_menu.cpp
void register_settings(core::ScreenManager& screens);    // settings.cpp
void register_game_rules(core::ScreenManager& screens);  // game_rules.cpp
void register_dialogs(core::ScreenManager& screens);     // dialogs.cpp
void register_load_game(core::ScreenManager& screens);   // load_game.cpp
void register_new_game(core::ScreenManager& screens);    // new_game.cpp
void register_dlc_list(core::ScreenManager& screens);    // dlc_list.cpp
void register_achievements(core::ScreenManager& screens);   // achievements.cpp
void register_character_window(core::ScreenManager& screens);   // character_window.cpp
void register_interaction_menu(core::ScreenManager& screens);   // interaction_menu.cpp
void register_interaction_window(core::ScreenManager& screens);   // interaction_window.cpp
void register_decisions(core::ScreenManager& screens);            // decisions.cpp
void register_lifestyle(core::ScreenManager& screens);             // lifestyle.cpp
void register_realm(core::ScreenManager& screens);                 // realm.cpp
void register_council(core::ScreenManager& screens);               // council.cpp
void register_court(core::ScreenManager& screens);                 // court.cpp
void register_intrigue(core::ScreenManager& screens);              // intrigue.cpp
void register_military(core::ScreenManager& screens);              // military.cpp
void register_title_view(core::ScreenManager& screens);            // title_view.cpp
void register_holding_view(core::ScreenManager& screens);          // holding_view.cpp
void register_declare_war(core::ScreenManager& screens);           // declare_war.cpp
void register_war_overview(core::ScreenManager& screens);          // war_overview.cpp
void register_find_title(core::ScreenManager& screens);            // find_title.cpp
void register_law_change(core::ScreenManager& screens);            // law_change.cpp
void register_court_appoint(core::ScreenManager& screens);         // court_appoint.cpp
void register_potential_councillor(core::ScreenManager& screens);  // potential_councillor.cpp
void register_faith(core::ScreenManager& screens);                 // faith.cpp
void register_culture(core::ScreenManager& screens);               // culture.cpp
void register_dynasty_house(core::ScreenManager& screens);         // dynasty_house.cpp
void register_simple_windows(core::ScreenManager& screens);        // simple_windows.cpp
void register_guest_list(core::ScreenManager& screens);            // guest_list.cpp: an activity's guests
void register_knights(core::ScreenManager& screens);               // knights.cpp
void register_inventory(core::ScreenManager& screens);             // inventory.cpp
void register_dynasty_legacy(core::ScreenManager& screens);        // dynasty_legacy.cpp
void register_message_settings(core::ScreenManager& screens);      // message_settings.cpp
void register_ledger(core::ScreenManager& screens);                // ledger.cpp
void register_trade_market(core::ScreenManager& screens);          // trade_market.cpp
void register_title_history(core::ScreenManager& screens);         // title_history.cpp
void register_trade_window(core::ScreenManager& screens);          // trade_window.cpp
void register_personal_beliefs(core::ScreenManager& screens);      // personal_beliefs.cpp
void register_holy_site(core::ScreenManager& screens);             // holy_site.cpp
void register_marriage(core::ScreenManager& screens);              // marriage.cpp
void register_culture_reform(core::ScreenManager& screens);        // culture_reform.cpp
void register_subject_contract(core::ScreenManager& screens);      // subject_contract.cpp
void register_men_at_arms_types(core::ScreenManager& screens);     // men_at_arms.cpp
void register_siege(core::ScreenManager& screens);                 // siege.cpp
void register_combat(core::ScreenManager& screens);                // combat.cpp
void register_war_results(core::ScreenManager& screens);           // war_results.cpp
void register_battle_summary(core::ScreenManager& screens);        // battle_summary.cpp
void register_travel_planner(core::ScreenManager& screens);        // travel_planner.cpp
void register_dynasty_tree(core::ScreenManager& screens);          // dynasty_tree.cpp
void register_memories(core::ScreenManager& screens);           // memories.cpp
void register_encyclopedia(core::ScreenManager& screens);   // encyclopedia.cpp
void register_credits(core::ScreenManager& screens);        // credits.cpp
void register_account(core::ScreenManager& screens);        // account.cpp
void register_host_game(core::ScreenManager& screens);      // host_game.cpp
void register_join_game(core::ScreenManager& screens);      // join_game.cpp
void register_loading(core::ScreenManager& screens);        // loading.cpp
void register_pause_menu(core::ScreenManager& screens);     // pause_menu.cpp
void register_lobby(core::ScreenManager& screens);          // lobby.cpp
void register_messages(core::ScreenManager& screens);     // messages.cpp: Ctrl+M
void register_events(core::ScreenManager& screens);       // events.cpp: every event window
void register_event_keys(core::InputManager& m);         // events.cpp: the number keys of events
void register_message_popup(core::ScreenManager& screens);   // message_popup.cpp
void register_tutorial(core::ScreenManager& screens);     // tutorial.cpp: the tutorial and advice window
void register_toast(core::ScreenManager& screens);        // toast.cpp: a toast as a pop-up
void register_alerts(core::ScreenManager& screens);       // alerts.cpp: Ctrl+A
void register_army_window(core::ScreenManager& screens);   // army_window.cpp: the army window with the map
void register_title_picks(core::ScreenManager& screens);   // title_pick_windows.cpp: Grant Titles, Revoke Title
void register_hub(core::ScreenManager& screens);          // hub.cpp: the hub, Ctrl+R and Ctrl+W

}  // namespace ck3::app
