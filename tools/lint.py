"""The rules of the code that a compiler does not check, checked (tools/check.sh runs this).

  uv run tools/lint.py      every rule over src/; exit status 1 on any breach, each listed with its file and line

The rules (each from .claude/rules/, where the reason is):
- parts: in a modelled screen's file (one that derives from ModelledScreen, or includes a header of src/app that
  does or that declares Parts: a helper building a piece of a modelled window), a part of the window is found by
  `part`, `part_text` or `need` (src/app/modelled_screen.h), which give the window back to the fallback when the
  part is gone; never by a bare `game::find`, `game::find_any`, `game::text_named` or `game::text_named_any`, which
  read silence instead. `optional_part` is for a part some DLC or mod gives; a line that means to search otherwise
  says why in a comment `lint: any (why)`. A why that leans on another check ("model() finds it", "emit() expects
  it") is checked: the name searched for appears on another line of the file that finds it through Parts; "the
  report itself" / "the check itself" is checked to be a line (or the next) that reports a part lacking or missing.
- waits: no count of seconds or of ticks stands in for waiting for the game (.claude/rules/screens.md, "Wait for a
  thing"): in src/app, a clock (`std::chrono`, `steady_clock`) appears only in the files of CLOCKS below, each for
  the reason given there. A new file that needs one is added with its reason, which is the decision to make.
- walked: every screen the mod registers is read by the walk (tools/walk.py: its SCREENS, FRONT, INGAME and the
  screens it reads on its way), which snapshots it for the replay, or is in UNWALKED below with why not. A screen
  whose key is made from a list ("event:" + a window) needs one of its kind walked.
- keys: every key the mod binds is named in README.md, the player's document (`Ctrl+A`, or a range: `Shift+1` to
  `Shift+5`). The bindings are the mod's own, as it registers them (build/mac/ck3replay --bindings).
- cases: every screen the walk reads by name (its SCREENS, FRONT and INGAME) has key sequences in
  tools/replay_cases.json, so the replay presses keys on it and not only reads it.
- changes: README.md changed and CHANGES.md not, against the last commit: a key's change is a player's change too.
- speech: what the mod speaks is localized (.claude/rules/locale.md): no string literal passed straight to
  `speech::speak`, `speak_aloud` or a NavigatorHost speak call in src/app.
"""
import os, re, subprocess, sys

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
    "map_view.cpp": "a cache's lifetime (the map's lists and a place's tooltip asked at most every two seconds)",
}

# The screens the walk does not read, and why.
UNWALKED = {
    "memories": "read as the character window's last stop (game.character_memories); alone only when the window closes under it",
    "overlay.text_entry": "typing into a game's field: the walk does not type",
    "mod_settings.capture": "taking a new key for an action: it waits for the next real key and would rebind one; "
                            "driven by hand (devlog 2026-12-01)",
    "building": "the front end being built: over before the walk can reach anything",
    "dialog:": "the game's small confirmations (delete a save, overwrite one, rename): every way the walk knows to open "
               "one is a step from changing a save; the exit dialog, a dialog of its own, is walked",
}
KEY = re.compile(r'(?:ModelledScreen|ModScreen|RowsScreen>)\("([a-z_.:]+)"|key\(\) const override \{ return "([a-z_.:]+)"')

ANY = re.compile(r"lint: any(?: \((.*)\))?")
LEANS = re.compile(r"finds|expects|says which part|lacking below|part\(\) reports")
CHECKED = re.compile(r"\b(part|part_text|need|expect|optional_part)\(|\.(find|text|text_any|expect|need|surface)\(|parts\(\)|parts_|parts->|lacking\(|missing\(")
LITERAL = re.compile(r'game::(?:find|find_any|text_named|text_named_any)\([^"]*"([^"]+)"')

FIND = re.compile(r"\bgame::(find|find_any|text_named|text_named_any)\(")
TIME = re.compile(r"std::chrono|steady_clock")
SPEAK = re.compile(r"\b(speech::speak|speak_aloud)\(\s*\"")


# The scancodes the mod binds, as README.md names the keys (game/keys.h).
KEY_NAMES = {40: "Enter", 88: "Enter", 41: "Escape", 42: "Backspace", 43: "Tab", 44: "Space", 54: "Comma",
             74: "Home", 75: "PageUp", 76: "Delete", 77: "End", 78: "PageDown", 79: "Right", 80: "Left", 81: "Down",
             82: "Up", 39: "0"}


def key_name(code):
    if 4 <= code <= 29:
        return chr(ord("A") + code - 4)
    if 30 <= code <= 38:
        return str(code - 29)
    if 58 <= code <= 69:
        return f"F{code - 57}"
    return KEY_NAMES.get(code, f"key {code}")


def keys_breaches():
    binary = os.path.join(ROOT, "build", "mac", "ck3replay")
    build = subprocess.run(["cmake", "--build", os.path.join(ROOT, "build", "mac"), "--target", "ck3replay"],
                           capture_output=True, text=True)
    if build.returncode != 0 or not os.path.isfile(binary):
        return [("README.md", 0, "keys", "could not build ck3replay to list the bindings")]
    out = subprocess.run([binary, "--bindings"], capture_output=True, text=True).stdout
    readme = "\n".join(lines(os.path.join(ROOT, "README.md")))
    named = set(re.findall(r"`([^`]+)`", readme))
    ranges = re.findall(r"`([A-Za-z+]*?)(\d)` to `\1(\d)`", readme)
    breaches = []
    for line in out.splitlines():
        action, code, ctrl, shift, alt = line.split("|")
        chord = ("Ctrl+" if ctrl == "1" else "") + ("Shift+" if shift == "1" else "") + ("Alt+" if alt == "1" else "") + \
            key_name(int(code))
        if chord in named:
            continue
        m = re.fullmatch(r"(.*?)(\d)", chord)
        if m and any(p == m.group(1) and lo <= m.group(2) <= hi for p, lo, hi in ranges):
            continue
        breaches.append(("README.md", 0, "keys", f"`{chord}` ({action}) is bound but README.md does not name it"))
    return breaches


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
            any_note = ANY.search(line)
            if any_note and not any_note.group(1):
                breaches.append((name, i + 1, "parts", "`lint: any` says no why: `lint: any (why)`"))
            elif any_note and re.search(r"report itself|check itself", any_note.group(1)):
                if not any(t in line + (text[i + 1] if i + 1 < len(text) else "") for t in ("lacking(", "missing(")):
                    breaches.append((name, i + 1, "parts", "`lint: any (the report itself)` on a line that reports nothing"))
            elif any_note and LEANS.search(any_note.group(1)):
                lit = LITERAL.search(code)
                if lit:
                    want = '"' + lit.group(1) + '"'
                    found = any(want in text[j] and j != i and
                                ("lint: any" not in text[j] or re.search(r"report itself|check itself", text[j])) and
                                (CHECKED.search(text[j].split("//")[0]) or
                                 (j + 1 < len(text) and CHECKED.search(text[j + 1].split("//")[0])))
                                for j in range(len(text)))
                    if not found:
                        breaches.append((name, i + 1, "parts", f"`lint: any ({any_note.group(1)})`, but no other line "
                                         f"finds {want} through Parts"))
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
    breaches += keys_breaches()
    # cases
    import json
    cases = json.load(open(os.path.join(ROOT, "tools", "replay_cases.json")))
    for n in re.findall(r'^\s*\("([a-z_.]+)",', walk_text, re.M):
        if n not in cases:
            breaches.append(("tools/replay_cases.json", 0, "cases", f"the walk reads {n!r}: give it key sequences here"))
    # changes
    changed = subprocess.run(["git", "-C", ROOT, "diff", "HEAD", "--name-only"], capture_output=True, text=True).stdout.split()
    if "README.md" in changed and "CHANGES.md" not in changed:
        breaches.append(("CHANGES.md", 0, "changes", "README.md changed since the last commit and CHANGES.md did not"))
    for name, line, rule, what in breaches:
        print(f"{name if '/' in name or name.endswith('.md') else 'src/app/' + name}:{line}: [{rule}] {what}")
    if breaches:
        sys.exit(f"{len(breaches)} breaches of the code's rules")
    print("no breach of the code's rules")


if __name__ == "__main__":
    main()
