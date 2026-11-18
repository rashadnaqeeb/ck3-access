"""Checks the mod's locale files and lists what each language still lacks.

    uv run tools/locale_status.py

English (locale/english) is the manifest. For every other game language this reports: a file that does not parse, a
key English lacks, a placeholder set that differs from English, a plural with the wrong number of forms, a folder
that is not a game language, and the keys still missing. Exit code 1 on any problem other than missing keys, which
are listed but allowed while a translation is in progress (pass --strict to fail on them too).
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent / "locale"
# The game's own language names, and how many plural forms each writes (src/core/loc.cpp plural_form_count).
LANGUAGES = {"english": 2, "french": 2, "german": 2, "spanish": 2, "polish": 3, "russian": 3,
             "simp_chinese": 1, "korean": 1, "japanese": 1}
PLACEHOLDER = re.compile(r"\{(\w+)((?:\|[^{}|]*)+)?\}")


def load(path, problems):
    try:
        pairs = json.loads(path.read_text(encoding="utf-8-sig"), object_pairs_hook=list)
    except (OSError, ValueError) as e:
        problems.append(f"{path.relative_to(ROOT)}: does not parse: {e}")
        return None
    table = {}
    for key, value in pairs:
        if not isinstance(value, str):
            problems.append(f"{path.relative_to(ROOT)}: {key}: value is not a string")
        elif key in table:
            problems.append(f"{path.relative_to(ROOT)}: {key}: duplicate key")
        else:
            table[key] = value
    return table


def main():
    strict = "--strict" in sys.argv[1:]
    problems, missing = [], {}
    english = {}
    for f in sorted((ROOT / "english").glob("*.json")):
        table = load(f, problems)
        if table is not None:
            english[f.name] = table
            for key, value in table.items():
                for m in PLACEHOLDER.finditer(value):
                    if m.group(2) and m.group(2).count("|") != LANGUAGES["english"]:
                        problems.append(f"english/{f.name}: {key}: plural needs {LANGUAGES['english']} forms")
    for d in sorted(p for p in ROOT.iterdir() if p.is_dir() and p.name != "english"):
        if d.name not in LANGUAGES:
            problems.append(f"{d.name}: not a game language")
            continue
        for f in sorted(d.glob("*.json")):
            if f.name not in english:
                problems.append(f"{d.name}/{f.name}: English has no such file")
                continue
            table = load(f, problems)
            if table is None:
                continue
            for key, value in table.items():
                if key not in english[f.name]:
                    problems.append(f"{d.name}/{f.name}: {key}: not an English key")
                    continue
                names = {m.group(1) for m in PLACEHOLDER.finditer(value)}
                wanted = {m.group(1) for m in PLACEHOLDER.finditer(english[f.name][key])}
                if names != wanted:
                    problems.append(f"{d.name}/{f.name}: {key}: placeholders {sorted(names)}, English has {sorted(wanted)}")
                for m in PLACEHOLDER.finditer(value):
                    if m.group(2) and m.group(2).count("|") != LANGUAGES[d.name]:
                        problems.append(f"{d.name}/{f.name}: {key}: plural needs {LANGUAGES[d.name]} forms")
    for name in LANGUAGES:
        if name == "english":
            continue
        lacking = []
        for fname, table in english.items():
            path = ROOT / name / fname
            have = load(path, []) if path.exists() else {}
            lacking += [f"{fname}: {k}" for k in table if k not in (have or {})]
        missing[name] = lacking
    total = sum(len(t) for t in english.values())
    print(f"English: {total} keys in {len(english)} files")
    for name, lacking in missing.items():
        print(f"{name}: {total - len(lacking)} of {total} translated")
        if "-v" in sys.argv[1:]:
            for line in lacking:
                print(f"  missing {line}")
    for p in problems:
        print(f"PROBLEM {p}")
    if problems or (strict and any(missing.values())):
        sys.exit(1)


if __name__ == "__main__":
    main()
