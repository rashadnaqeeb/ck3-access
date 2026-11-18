"""The game's own interface files (.gui) and words (.yml), read on the machine that has the game: what a window is
made of, which widget carries the click, what a key says. This is the reading every modelled screen starts with.

  uv run tools/gui.py find NAME            where a widget name, a type or any text is defined or used in the .gui files
  uv run tools/gui.py outline FILE [FROM [TO]]   the lines of a .gui file that say what it is made of (names, types,
                                           texts, clicks, data, visibility, tooltips, shortcuts), with line numbers
  uv run tools/gui.py block FILE LINE      the whole { } block around a line: one widget, complete
  uv run tools/gui.py type NAME            the definition of a .gui type (`type NAME = ...`), complete
  uv run tools/gui.py loc KEY [--all]      what the game says for a localization key, in English (or every language)
  uv run tools/gui.py text WORDS           the keys whose English text contains WORDS (to find a window by what it shows)

FILE is a path under the game folder or just the file's name (frontend_bookmarks.gui). Nothing here is kept:
never copy what these print into the repo (CLAUDE.md, "Never ship anything derived from Paradox's files")."""
import argparse, glob, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gamepath

ROOTS = [os.path.join(gamepath.GAME_DIR, d, "gui") for d in ("game", "jomini", "clausewitz")]
LOCS = [os.path.join(gamepath.GAME_DIR, d, "localization") for d in ("game", "jomini", "clausewitz")]
KEYS = re.compile(r"\b(name|text|raw_text|onclick|onrightclick|datamodel|datacontext|visible|enabled|tooltip|"
                  r"tooltipwidget|shortcut|down|checked|layer|using|blockoverride|block|selectedindex|"
                  r"onselectionchanged|ontextedited|onreturnpressed|onvaluechanged|value|min|max)\b\s*=?|"
                  r"^\s*(type\s+\w+\s*=|types\s+\w+|\w+\s*=\s*\{\s*$|template\s+\w+)")


def gui_files():
    for root in ROOTS:
        yield from glob.glob(os.path.join(root, "**", "*.gui"), recursive=True)


def resolve(name):
    if os.path.isfile(name):
        return name
    hits = [p for p in gui_files() if p.endswith(os.sep + name) or os.path.basename(p) == name or p.endswith(name)]
    if len(hits) != 1:
        sys.exit(f"{len(hits)} files match {name!r}" + "".join("\n  " + h for h in hits[:20]))
    return hits[0]


def lines_of(path):
    with open(path, encoding="utf-8-sig", errors="replace") as f:
        return [l.rstrip("\n").expandtabs(2) for l in f]


def short(path):
    return os.path.relpath(path, gamepath.GAME_DIR)


def find(needle):
    n = 0
    for path in gui_files():
        for i, line in enumerate(lines_of(path), 1):
            if needle in line:
                n += 1
                if n <= 80:
                    print(f"{short(path)}:{i}: {line.strip()[:160]}")
    print(f"{n} line(s)" + (", first 80 shown" if n > 80 else ""))


def outline(path, start, end):
    ls = lines_of(path)
    end = min(end or len(ls), len(ls))
    print(f"== {short(path)}  lines {start}-{end} of {len(ls)}")
    for i in range(max(start, 1), end + 1):
        line = ls[i - 1]
        bare = line.strip()
        if not bare or bare.startswith("#"):
            continue
        if KEYS.search(line) and not re.match(r"\s*(name\s*=\s*\"?(_show|_hide|_mouse\w*|mask|a|b|c)\"?)\s*$", line):
            print(f"{i:5}: {line[:170]}")


def block(path, line_no):
    ls = lines_of(path)
    depth, start = 0, None
    for i in range(line_no - 1, -1, -1):                 # the nearest line above that opens a block still open here
        depth += ls[i].count("}") - ls[i].count("{")
        if depth < 0:
            start = i
            break
    if start is None:
        sys.exit("that line is not inside a block")
    return print_block(path, ls, start)


def print_block(path, ls, start):
    depth = 0
    print(f"== {short(path)}  from line {start + 1}")
    for i in range(start, len(ls)):
        if ls[i].strip():
            print(f"{i + 1:5}: {ls[i][:190]}")
        depth += ls[i].count("{") - ls[i].count("}")
        if depth <= 0 and i > start:
            break


def type_def(name):
    rx = re.compile(r"^\s*type\s+" + re.escape(name) + r"\s*=")
    n = 0
    for path in gui_files():
        ls = lines_of(path)
        for i, line in enumerate(ls):
            if rx.search(line):
                n += 1
                print_block(path, ls, i)
    if not n:
        print("no such type")


def loc_files(language):
    """Every file of that language: the game keeps them in a folder per language, the engine's libraries by name."""
    out = []
    for root in LOCS:
        out += glob.glob(os.path.join(root, "**", f"*_l_{language}.yml"), recursive=True)
    return out


def languages():
    names = set()
    for root in LOCS:
        for path in glob.glob(os.path.join(root, "**", "*_l_*.yml"), recursive=True):
            names.add(os.path.basename(path).rsplit("_l_", 1)[1][:-4])
    return sorted(names)


def loc(key, every):
    rx = re.compile(r"^\s*" + re.escape(key) + r":\d*\s*(.*)$")
    for language in (languages() if every else ["english"]):
        for path in loc_files(language):
            with open(path, encoding="utf-8-sig", errors="replace") as f:
                for line in f:
                    m = rx.match(line)
                    if m:
                        print(f"{language}: {m.group(1).strip()[:400]}")


def text(words):
    n = 0
    low = words.lower()
    for path in loc_files("english"):
        with open(path, encoding="utf-8-sig", errors="replace") as f:
            for line in f:
                if low in line.lower():
                    n += 1
                    if n <= 60:
                        print(f"{os.path.basename(path)}: {line.strip()[:220]}")
    print(f"{n} line(s)" + (", first 60 shown" if n > 60 else ""))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("find"); s.add_argument("needle")
    s = sub.add_parser("outline"); s.add_argument("file"); s.add_argument("start", nargs="?", type=int, default=1); s.add_argument("end", nargs="?", type=int, default=0)
    s = sub.add_parser("block"); s.add_argument("file"); s.add_argument("line", type=int)
    s = sub.add_parser("type"); s.add_argument("name")
    s = sub.add_parser("loc"); s.add_argument("key"); s.add_argument("--all", action="store_true")
    s = sub.add_parser("text"); s.add_argument("words")
    a = ap.parse_args()
    if a.cmd == "find": find(a.needle)
    elif a.cmd == "outline": outline(resolve(a.file), a.start, a.end)
    elif a.cmd == "block": block(resolve(a.file), a.line)
    elif a.cmd == "type": type_def(a.name)
    elif a.cmd == "loc": loc(a.key, a.all)
    elif a.cmd == "text": text(a.words)


if __name__ == "__main__":
    main()
