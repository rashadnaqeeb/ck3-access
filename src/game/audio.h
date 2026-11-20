#pragma once
// The game's own sounds (FMOD Studio events, "event:/SFX/UI/..."), played the way the .gui plays one from a click
// (`PlaySfxEvent`). CALLS THE ENGINE. Game thread only.

namespace ck3::game::audio {

// The sound a window of the game's plays when it opens and when it closes (gui/shared/sounds.gui,
// Sound_WindowShow_Standard and Sound_WindowHide_Standard, used by about a hundred windows).
inline constexpr const char* kWindowShow = "event:/SFX/UI/Generic/Windows/sfx_ui_generic_window_standard_show";
inline constexpr const char* kWindowHide = "event:/SFX/UI/Generic/Windows/sfx_ui_generic_window_standard_hide";

// CALLS THE ENGINE: plays the event once. Nothing when the game's audio is not up or this build's binding lacks it;
// an unknown event is the game's own "couldn't get event info" line in its log, and silence.
void play(const char* event);

}  // namespace ck3::game::audio
