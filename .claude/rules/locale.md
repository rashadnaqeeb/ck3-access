---
paths:
  - "locale/**"
  - "src/core/loc.*"
  - "src/core/message_builder.h"
  - "tools/locale_status.py"
  - "docs/translating.md"
---

# The mod's words (decided 2026-11-18)

- Every string the mod speaks is localized, in all nine languages CK3 ships: `l_english`, `l_french`, `l_german`,
  `l_spanish`, `l_polish`, `l_russian`, `l_simp_chinese`, `l_korean`, `l_japanese`. No English literal in a speech
  path, ever; debug output is the only exception. Game text passes through untouched.
- **The mod's own words are terse** (the user, 2026-11-21: "blind people are not 5 year olds ... we're looking for
  terse, effective communication"): the fact, not a sentence about it ("Marching", "Nothing above", "river"; not
  "Order given", "Nothing above Munster", "river crossing"). No "you", no restating what the player just did or
  where they are. Every language the same. The GAME'S text is never shortened or reworded: it passes through.
- Speech is a deferred message (table, key, variables) resolved at the output boundary, as wotr-access's `Message`.
  `loc::text("key", {{"name", value}})` for speech made now, `loc::Message` for text stored and resolved later.
- Files: flat JSON per language, `locale/<language>/<table>.json`, English the complete manifest and the fallback.
  The language follows the game's own setting, polled, so a mid-session switch applies at once.
- Joining and plurals go through per-language rules, never a literal ", ". Anything spoken with more than one part
  is composed through `MessageBuilder`; never add a second joining helper.
- **A change that adds or changes an English key translates it into the other eight languages in the same
  change**; `uv run tools/locale_status.py [-v]` must show every language complete. The rules for whoever
  translates are `docs/translating.md`.
