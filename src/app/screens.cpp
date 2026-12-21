#include "app/screens.h"

#include "app/mod_settings.h"

namespace ck3::app {

void register_screens(core::ScreenManager& screens) {
  register_main_menu(screens);
  register_settings(screens);
  register_game_rules(screens);
  register_dialogs(screens);
  register_load_game(screens);
  register_new_game(screens);
  register_dlc_list(screens);
  register_achievements(screens);
  register_character_window(screens);
  register_army_window(screens);
  register_title_picks(screens);
  register_interaction_menu(screens);
  register_interaction_window(screens);
  register_decisions(screens);
  register_lifestyle(screens);
  register_realm(screens);
  register_council(screens);
  register_court(screens);
  register_intrigue(screens);
  register_military(screens);
  register_title_view(screens);
  register_holding_view(screens);
  register_declare_war(screens);
  register_war_overview(screens);
  register_find_title(screens);
  register_law_change(screens);
  register_court_appoint(screens);
  register_potential_councillor(screens);
  register_faith(screens);
  register_culture(screens);
  register_dynasty_house(screens);
  register_simple_windows(screens);
  register_guest_list(screens);
  register_knights(screens);
  register_inventory(screens);
  register_dynasty_legacy(screens);
  register_message_settings(screens);
  register_ledger(screens);
  register_trade_market(screens);
  register_title_history(screens);
  register_trade_window(screens);
  register_personal_beliefs(screens);
  register_holy_site(screens);
  register_marriage(screens);
  register_culture_reform(screens);
  register_subject_contract(screens);
  register_men_at_arms_types(screens);
  register_siege(screens);
  register_combat(screens);
  register_war_results(screens);
  register_battle_summary(screens);
  register_travel_planner(screens);
  register_dynasty_tree(screens);
  register_memories(screens);
  register_encyclopedia(screens);
  register_credits(screens);
  register_account(screens);
  register_host_game(screens);
  register_join_game(screens);
  register_loading(screens);
  register_pause_menu(screens);
  register_lobby(screens);
  register_hub(screens);
  register_alerts(screens);
  register_messages(screens);
  register_toast(screens);
  register_tutorial(screens);
  register_message_popup(screens);
  register_events(screens);
  mod_settings::register_screen(screens);
}

}  // namespace ck3::app
