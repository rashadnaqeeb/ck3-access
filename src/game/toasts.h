#pragma once
// The game's toasts (one shown at a time on the `toasts` layer, the rest queued; docs/game-facts.md, "Toasts"),
// driven the way the toast's own widget drives them: held while the pointer is over it, dismissed by its button.
// CALLS THE ENGINE where marked. Game thread only.

namespace ck3::game::toasts {

// How many toasts there are, the one shown included; 0 outside a game; -1 when this build's binding cannot say.
int count();
// CALLS THE ENGINE: the game holds the toast shown (it does not count down to hiding it), as while the mouse is over
// it. release() lets it count down again, with a moment's grace.
void hold();
void release();
// CALLS THE ENGINE: the toast's dismiss: the next queued toast is shown, or the toasts hide when none is left.
void dismiss();

}  // namespace ck3::game::toasts
