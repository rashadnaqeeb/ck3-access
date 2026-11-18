# Translating CK3 Access

Instructions for Claude, which translates every string the mod speaks. Read all of this before translating, and
follow it for each language. Adapted from Hades 2 Access's `docs/translating.md`.

## What to translate

- The mod speaks two kinds of text. The game's own text (names, descriptions, button labels, tooltips) comes from
  the game in the player's language and is never translated here. The mod's own words are in
  `locale/english/*.json`; those are what you translate.
- Translate into each of the game's languages, using the game's name for it as the folder name: `french`,
  `german`, `spanish`, `polish`, `russian`, `simp_chinese`, `korean`, `japanese`. Each folder gets every file in
  `locale/english/`, with every key.
- When English gains or changes a key, update every language in the same change. `uv run tools/locale_status.py -v`
  lists the keys each language lacks.

## Files and keys

- A file is a flat JSON object of key and text: `"role.button": "button"`. Keep every key exactly as it is, and the
  files' key order. Translate only the text on the right.
- Never add a key English lacks. Never translate a key.
- Write UTF-8 with real characters, not `\u` escapes, so the files can be read and reviewed.

## Use the game's words

The players already know the game in their language. Wherever a mod string names something the game also names, use
the game's word for it, not your own translation.

- The game's text is under the install's `game/localization/<language>/` (and `jomini/localization/`), in `.yml`
  files of `KEY: "text"` lines. Find the English term in `english/`, note its key, and read the same key in the
  target language. Example: the game's word for a tooltip is the one in `SETTING_TOOLTIP_DELAY`
  (`settings_l_<language>.yml`): "infobulle" in French, "Tooltip" in German, "ayuda emergente" in Spanish,
  "podpowiedź" in Polish, "подсказка" in Russian, "弹框提示" in Chinese, "툴팁" in Korean, "ツールチップ" in Japanese.
- Never copy game text into this repository beyond the single words and short terms a string needs; the mod reads
  the game's text on the player's machine instead.

## Style

- The text is spoken by a screen reader, often many times a minute. Be as short as the English, and shorter if the
  language allows; never pad with politeness or articles a screen reader would drop.
- Role words (`role.*`), states (`state.*`) and values (`value.*`) are spoken right after a name ("Settings,
  button", "Music, toggle, on"). Use the word a screen reader in that language uses for the same thing: what NVDA,
  JAWS or VoiceOver says for a button, a slider, a toggle. Lowercase as English does unless the language
  capitalizes nouns.
- A state must not collide with a value. French "désactivé" is both "off" and "disabled", so `state.disabled` is
  "non disponible" and `value.off` is "désactivé"; check the same pair in every language.
- Address the player as the game does in that language (formal or informal).

## Placeholders

- Words in braces are filled in by the mod: in `"{index} of {count}"`, `{index}` and `{count}` become numbers or
  names. Keep each one exactly (same name, same braces) and move it where the language needs it:
  `"{index} sur {count}"`, `"{count}の{index}"`.
- Use every placeholder the English uses, and no others.

## Plurals

- A word that depends on a number is the number's placeholder followed by one form per plural category of the
  language, separated by `|`: `"{count} {count|heir|heirs}"`. The placeholder with forms speaks only the chosen
  form, so keep `{count}` beside it if the number should be heard.
- Forms, in the order to write them (`src/core/loc.cpp`, `plural_form`):
  - english, german, spanish: one, other.
  - french: one (0 and 1), other.
  - russian: one (1, 21, 31...), few (2 to 4, 22 to 24...), many (0, 5 to 20, 25...).
  - polish: one (only 1), few (2 to 4, 22 to 24...), many (the rest).
  - simp_chinese, korean, japanese: one form, or a counter word if the language uses one.

## Punctuation

`punctuation.json` says how the language joins pieces of speech. Each value includes its spaces.

- `list`: between facts read one after another ("Settings, button, 2 of 7"). `", "` for European languages and
  Korean, `"，"` for Chinese, `"、"` for Japanese.
- `words`: between words the mod joins. `" "` for languages written with spaces, including Korean; `""` for
  Chinese and Japanese.
- `sentence`: put between lines that carry no punctuation of their own. `". "` for European languages and Korean;
  `"。"` for Chinese and Japanese.

## Notes on some keys

- `ui.json`
  - `nav.position`: where the focused item sits in its list: "2 of 5".
  - `role.heading_level`: a heading row inside the tooltip reader: "Prestige, heading level 1".
  - `search.no_match`: after typing letters that match nothing; `{text}` is what was typed.
  - `tooltip.view`, `tooltip.links_title`: the chooser shown when a control has its own tooltip and words inside
    it that have theirs.
- `input.json`: modifier names (`mod.*`) and, later, key names. A key ending in `.macos` is used on the Mac in
  place of the plain one (Option for Alt). Use the names printed on keyboards sold in that language's market
  (German Strg, French Maj, Spanish Mayús).

## Checking

- `uv run tools/locale_status.py` must report no PROBLEM line: none of a file that does not parse, a key English
  lacks, a placeholder set that differs from English, a plural with the wrong number of forms, or a folder that is
  not a game language. The unit tests (`cmake --build build/mac --target check`) fail on the same problems.
- Ask the player to set the game to the language and listen to a menu. The player is the final check, as with
  everything the mod speaks. As of 2026-11-18 no translation has been heard by anyone.
