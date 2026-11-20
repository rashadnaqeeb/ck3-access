#pragma once
// What the mod says unprompted in a game (the user, 2026-11-20): a new message in the feed and a new alert or offer,
// as kind and title ("Message: Heir Born", "Offer: Marriage Proposal"). Toasts and pop-ups are not here: they open
// as screens of their own. Queued, never interrupting.

namespace ck3::app::announcer {

// Once per tick, after the screens: looks at the feed and the top bar and says what is new since the last look.
// What is there when a game is first seen is not new.
void tick(bool in_game);
void reset();

}  // namespace ck3::app::announcer
