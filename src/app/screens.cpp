#include "app/screens.h"

namespace ck3::app {

void register_screens(core::ScreenManager& screens) {
  register_main_menu(screens);
  register_settings(screens);
  register_game_rules(screens);
  register_dialogs(screens);
  register_load_game(screens);
}

}  // namespace ck3::app
