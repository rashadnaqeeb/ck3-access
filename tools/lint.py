"""The rules of the code that a compiler does not check, checked (tools/check.sh runs this).

  uv run tools/lint.py      every rule over src/; exit status 1 on any breach, each listed with its file and line

The rules (each from .claude/rules/, where the reason is):
- parts: in a modelled screen's file (one that derives from ModelledScreen, or includes a header of src/app that
  does or that declares Parts: a helper building a piece of a modelled window), a part of the window is found by
  `part`, `part_text` or `need` (src/app/modelled_screen.h), which give the window back to the fallback when the
  part is gone; never by a bare `game::find`, `game::find_any`, `game::text_named` or `game::text_named_any`, which
  read silence instead. `optional_part` is for a part some DLC or mod gives; a line that means to search otherwise
  says why in a comment containing `lint: any`.
- waits: no count of seconds or of ticks stands in for waiting for the game (.claude/rules/screens.md, "Wait for a
  thing"): in src/app, a clock (`std::chrono`, `steady_clock`) appears only in the files of CLOCKS below, each for
  the reason given there. A new file that needs one is added with its reason, which is the decision to make.
- walked: every screen the mod registers is read by the walk (tools/walk.py: its SCREENS, FRONT, INGAME and the
  screens it reads on its way), which snapshots it for the replay, or is in UNWALKED below with why not. A screen
  whose key is made from a list ("event:" + a window) needs one of its kind walked.
- speech: what the mod speaks is localized (.claude/rules/locale.md): no string literal passed straight to
  `speech::speak`, `speak_aloud` or a NavigatorHost speak call in src/app.
"""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
APP = os.path.join(ROOT, "src", "app")

# The files of src/app allowed a clock, and what for (none of them waits for the game).
CLOCKS = {
    "app.cpp": "the key repeat and the type-ahead's timing (the player's own pace)",
    "core.cpp": "the cost of a tick and how often the mod is called, for `core status`",
    "speech.cpp": "speech's two seconds to shut down",
    "surface_screen.cpp": "how long a building took, for the log",
    "character_table.cpp": "a cache's lifetime (a cell asked of the game at most once a second)",
    "character_table.h": "a cache's lifetime",
    "hud_rows.cpp": "a cache's lifetime (an expression asked at most once a second)",
}

# The screens the walk does not read, and why.
UNWALKED = {
    "memories": "read as the character window's last stop (game.character_memories); alone only when the window closes under it",
    "overlay.text_entry": "typing into a game's field: the walk does not type",
    "building": "the front end being built: over before the walk can reach anything",
    "dialog:": "the game's small confirmations (delete a save, overwrite one, rename): every way the walk knows to open "
               "one is a step from changing a save; the exit dialog, a dialog of its own, is walked",
}
KEY = re.compile(r'(?:ModelledScreen|ModScreen|RowsScreen>)\("([a-z_.:]+)"|key\(\) const override \{ return "([a-z_.:]+)"')

FIND = re.compile(r"\bgame::(find|find_any|text_named|text_named_any)\(")
TIME = re.compile(r"std::chrono|steady_clock")
SPEAK = re.compile(r"\b(speech::speak|speak_aloud)\(\s*\"")


def lines(path):
    with open(path, encoding="utf-8") as f:
        return f.read().splitlines()


def main():
    breaches = []
    # The headers that make a file a modelled screen's: modelled_screen.h, and every header of src/app that derives
    # from ModelledScreen or includes one of these.
    parts_headers = {"modelled_screen.h"}
    for _ in range(4):
        for name in os.listdir(APP):
            if name.endswith(".h") and name not in parts_headers:
                t = "\n".join(lines(os.path.join(APP, name)))
                if "public ModelledScreen" in t or any(f'#include "app/{h}"' in t for h in parts_headers):
                    parts_headers.add(name)
    for name in sorted(os.listdir(APP)):
        if not name.endswith((".cpp", ".h")):
            continue
        path = os.path.join(APP, name)
        text = lines(path)
        modelled = name not in ("modelled_screen.cpp", "modelled_screen.h") and (any("public ModelledScreen" in l for l in text) or
                                                       any(f'#include "app/{h}"' in l for l in text for h in parts_headers))
        for i, line in enumerate(text):
            code = line.split("//")[0]
            if modelled and FIND.search(code) and "lint: any" not in line:
                breaches.append((name, i + 1, "parts", "a bare " + FIND.search(code).group(0)[:-1] +
                                 ": use part / part_text / need (or optional_part, saying why)"))
            if TIME.search(code) and name not in CLOCKS:
                breaches.append((name, i + 1, "waits", "a clock in the app: wait for a thing, not a time "
                                 "(or add the file to CLOCKS in tools/lint.py with its reason)"))
            if SPEAK.search(code):
                breaches.append((name, i + 1, "speech", "a string literal spoken: localize it (loc::text)"))
    # walked
    walk_text = "\n".join(lines(os.path.join(ROOT, "tools", "walk.py")))
    walked = set(re.findall(r'"([a-z_.:]+)"', walk_text))
    for name in sorted(os.listdir(APP)):
        if not name.endswith(".cpp"):
            continue
        for i, line in enumerate(lines(os.path.join(APP, name))):
            for m in KEY.finditer(line):
                key = m.group(1) or m.group(2)
                if key in UNWALKED:
                    continue
                ok = any(w.startswith(key) for w in walked) if key.endswith(":") else key in walked
                if not ok:
                    breaches.append((name, i + 1, "walked", f"the screen {key!r} is not read by tools/walk.py "
                                     "(a scenario for it, or UNWALKED in tools/lint.py with why not)"))
    for name, line, rule, what in breaches:
        print(f"src/app/{name}:{line}: [{rule}] {what}")
    if breaches:
        sys.exit(f"{len(breaches)} breaches of the code's rules")
    print("no breach of the code's rules")


if __name__ == "__main__":
    main()
