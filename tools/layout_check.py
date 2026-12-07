"""Checks the Mac layout table (src/mac/game_binding.cpp) against the game's program file: every offset the mod
reads a member at must still appear in the code of the game function it was read from. Run it after a game patch,
before adding the new build to src/mac/game_build.cpp; a member that moved shows up here, not as nonsense spoken
to a player.

  uv run tools/layout_check.py          check; exit status 1 when an offset is gone from its function, or a
                                        function is gone or no longer one function
  uv run tools/layout_check.py -v       also print the instruction each offset was found in, and each changed
                                        function's difference whole

Each line of the table reads   at.<member> = <value>;   // [Function; Function]   with the functions named as
tools/disasm.py takes them, or   // [-: why]   for a number that is not an offset in a function's code (a flag
bit, a vtable slot, an enum's value): those are listed as NOT CHECKED, to be looked at by hand.

It also keeps the SHAPE of every function it reads (the instructions without their addresses) per game build,
under build/layout/ (derived from the game, so not in the repo). With a record of an earlier build beside it, it
says which functions changed since: an offset can still appear in a function that was rewritten around it, and
such a function wants reading again. A check that passes is necessary, not sufficient: the offset appearing
somewhere in the function does not prove it is still the same member."""
import difflib, hashlib, json, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import disasm, sym

TABLE = os.path.join(sym.ROOT, "src", "mac", "game_binding.cpp")
LINE = re.compile(r"^\s*at\.(\w+(?:\[\d+\])?)\s*=\s*(0x[0-9a-fA-F]+|\d+);\s*//\s*\[(.*)\]\s*$")
ADDRESS = re.compile(r"#?0x1[0-9a-f]{8}\b")          # a code or data address: different in every build


def listing(dis, name):
    """The function's instructions, or a string saying why there are none."""
    try:
        start, full = disasm.resolve(name, "arm64")
    except SystemExit:
        return None, "not found, or more than one function has this name"
    lines = [l for l in dis.function(start, full, 0) if l.startswith("  ")]
    return lines, full


def shape_text(lines):
    """The function's instructions with every address in them left out: what stays the same from build to build
    unless the function's own code changed."""
    return "\n".join(ADDRESS.sub("ADDR", " ".join(l.split()[1:]).split(";")[0]) for l in lines)


PAGE = re.compile(r"^adrp (x\d+), ")
OFFSET_OF_PAGE = re.compile(r"^(?:add x\d+, (x\d+), |(?:ldr|str|ldp|stp|ldrb|strb|ldrh|strh|ldrsw|ldrsb|ldrsh|ldur|stur)\b.*\[(x\d+), )#(0x[0-9a-f]+|\d+)")
WRITES = re.compile(r"^(?!st|cmp|cmn|tst|b\b|b\.|cb|tb|ret)\w+ [xw](\d+)\b(?:, [xw](\d+)\b, \[)?")


def without_pages(text):
    """The shape without the rest of each address an adrp begins (the add, load or store that completes it): data
    moved to another place in the file is not a change to the function. Straight-line code only: a page register is
    forgotten when written again, at a call (x0 to x18) and after a jump."""
    pages, out = set(), []
    for line in text.split("\n"):
        m = OFFSET_OF_PAGE.match(line)
        kept = line
        if m and (m.group(1) or m.group(2)) in pages:
            kept = line[:m.start(3)] + "PAGEOFF" + line[m.end(3):]
        out.append(kept.rstrip())
        page = PAGE.match(line)
        if page:
            pages.add(page.group(1))
            continue
        if re.match(r"^(bl|blr|blraa)\b", line):
            pages = {r for r in pages if int(r[1:]) > 18}
        elif re.match(r"^(b|br|ret)\b(?!\.)", line):
            pages = set()
        w = WRITES.match(line)
        if w:
            pages -= {"x" + r for r in w.groups() if r}
    return "\n".join(out)


def shape(lines):
    return hashlib.sha1(shape_text(lines).encode()).hexdigest()


def main():
    verbose = "-v" in sys.argv[1:]
    limit = 100000 if verbose else 30      # lines of a changed function's difference
    sym.need("arm64")
    dis = disasm.Disassembler("arm64")
    rows = []
    for line in open(TABLE):
        m = LINE.match(line)
        if m:
            rows.append((m.group(1), int(m.group(2), 0), m.group(3).strip()))
    if not rows:
        sys.exit(f"no layout lines found in {TABLE}: has its format changed?")
    bad, unchecked, shapes, cache, texts = 0, 0, {}, {}, {}
    for member, value, source in rows:
        if source.startswith("-:"):
            unchecked += 1
            print(f"NOT CHECKED  {member} = {value:#x}: {source[2:].strip()}")
            continue
        wanted = re.compile(rf"#(0x{value:x}|{value})(?![0-9a-fx])")
        for name in [n.strip() for n in source.split(";") if n.strip()]:
            if name not in cache:
                cache[name] = listing(dis, name)
            lines, full = cache[name]
            if lines is None:
                bad += 1
                print(f"FAIL         {member} = {value:#x}: {name}: {full}")
                continue
            shapes[full] = shape(lines)
            texts[full] = shape_text(lines)
            hit = next((l for l in lines if wanted.search(l)), None)
            if hit is None:
                bad += 1
                print(f"FAIL         {member} = {value:#x}: that offset does not appear in {full} any more ({len(lines)} instructions)")
            else:
                print(f"ok           {member} = {value:#x} in {full}" + (f"\n               {hit.strip()}" if verbose else ""))

    # the shapes, for the next build to be compared with
    stamp = sym.stamp()
    folder = os.path.join(sym.ROOT, "build", "layout")
    os.makedirs(folder, exist_ok=True)
    mine = os.path.join(folder, hashlib.sha1(stamp.encode()).hexdigest()[:12] + ".json")
    with open(mine, "w") as f:
        json.dump({"stamp": stamp, "shapes": shapes, "texts": texts}, f, indent=1)
    others = [os.path.join(folder, n) for n in os.listdir(folder) if n.endswith(".json") and os.path.join(folder, n) != mine]
    if others:
        before = json.load(open(max(others, key=os.path.getmtime)))
        old_texts = {n: without_pages(t) for n, t in before.get("texts", {}).items()}
        new_texts = {n: without_pages(t) for n, t in texts.items()}
        changed = [n for n, h in shapes.items() if before["shapes"].get(n) not in (None, h)
                   and old_texts.get(n) != new_texts[n]]
        gone = [n for n in before["shapes"] if n not in shapes]
        print(f"compared with the record of another build ({before['stamp']}): {len(changed)} function(s) changed shape")
        for n in changed:
            print(f"CHANGED      {n}: read it again (tools/disasm.py), its offsets may mean something else now")
            # what changed, when the earlier build's record kept the instructions (records made before 2026-11-19
            # kept only a hash, and the game's old program file is gone once Steam has patched it)
            old_text = old_texts.get(n)
            if old_text is None:
                print("               (the earlier record has no listing to compare with)")
                continue
            diff = [l for l in difflib.unified_diff(old_text.split("\n"), new_texts[n].split("\n"), "before", "now", lineterm="", n=1)][2:]
            for l in diff[:limit]:
                print("               " + l)
            if len(diff) > limit:
                print(f"               ... {len(diff) - limit} more lines")
        for n in gone:
            print(f"GONE         {n}: was read for the earlier build, is not among this build's sources")
        bad += len(changed)
    else:
        print("no record of another build to compare function shapes with (this build's is now kept in build/layout/)")
    print(f"{len(rows) - unchecked} offsets checked, {unchecked} not checkable this way, {bad} FAILED" if bad else
          f"{len(rows) - unchecked} offsets checked and found, {unchecked} not checkable this way")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
