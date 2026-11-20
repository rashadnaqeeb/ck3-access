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
void register_hub(core::ScreenManager& screens);          // hub.cpp: the hub, Ctrl+R and Ctrl+W

// Focus moved to a row that has no widget behind it (a row read from the game's data, not from the screen): the
// screen that made the row scrolls the game's own list to it, so what is on screen is what is being read.
void follow_game_rules(const core::ControlId& focus);    // game_rules.cpp

}  // namespace ck3::app
