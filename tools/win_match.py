"""The Mac's function names carried to the Windows ck3.exe in bulk: every function matched that can be, by the strings
it alone mentions, the virtual tables, and then the calls of the functions already matched (docs/platforms.md,
"Getting a Windows table from the Mac's names"; this is that method as a program).

  uv run tools/win_match.py build             read both programs and match (a few minutes; after a game patch, once the
                                              Mac's `sym.py dump` and `disasm_all.py` and the Windows exe are of the SAME
                                              build); writes build/windows/match.pickle and auto-names.tsv
  uv run tools/win_match.py find REGEX        matched functions by Mac name: address, evidence, sizes
  uv run tools/win_match.py who 'NAME'        a Mac function (exact name, or a unique prefix) that did NOT match, or to check one
                                              that did: the Windows functions its matched callers call, and those that call
                                              its matched callees, best first
  uv run tools/win_match.py data 'NAME'       a Mac global: the Windows data addresses the functions that use it use, best first
  uv run tools/win_match.py side 'NAME'       the two bodies' strings, calls and globals next to each other

A match is EVIDENCE, NOT PROOF: MSVC inlines small functions into their callers, and a caller can then be taken for what
it swallowed. Read both functions whole before a row uses one (.claude/rules/binding.md)."""
import argparse, bisect, collections, difflib, glob, math, os, pickle, re, sys
from multiprocessing import Pool

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAC = os.path.join(ROOT, "build", "disasm", "arm64")
OUT = os.path.join(ROOT, "build", "windows", "match.pickle")
AUTO = os.path.join(ROOT, "build", "windows", "auto-names.tsv")
CLIP = 48          # strings are compared by their first characters (the Mac listing cuts long ones)

# ---- the Mac: {address: (size, name, [tokens in order])}; a token is ("s", text), ("c", address), ("d", name), ("v", class)
HEAD = re.compile(r"^=== 0x([0-9a-f]+)\s+0x([0-9a-f]+) bytes\s+(.*)$")
NOTE = re.compile(r"^  [0-9a-f]+\s+(\S+)\s+(.*?)    ; (.*)$")


def unescape(s):
    return s.replace("\\n", "\n").replace('\\"', '"').replace("\\t", "\t")


def mac_file(path):
    out, cur = {}, None
    for line in open(path, errors="replace"):
        if line.startswith("=== 0x"):
            m = HEAD.match(line)
            cur = []
            out[int(m[1], 16)] = (int(m[2], 16), m[3].strip(), cur)
            begin, end = int(m[1], 16), int(m[1], 16) + int(m[2], 16)
            continue
        if cur is None or "    ; " not in line:
            continue
        m = NOTE.match(line.rstrip("\n"))
        if not m:
            continue
        op, args, note = m.groups()
        if op in ("bl", "b") and args.startswith("#0x"):
            t = int(args[1:], 16)
            if not begin <= t < end:
                cur.append(("c", t))
        elif note.startswith('"'):
            text = unescape(note[1:].split('"')[0] if '"' not in note[1:-1] else note[1:].rstrip('"'))
            if len(text) >= 4:
                cur.append(("s", text[:CLIP]))
        elif note.startswith("vtable for "):
            cur.append(("v", re.sub(r"\+0x[0-9a-f]+$", "", note[11:])))
        elif op == "add" and "(" in note and "got ->" not in note and not note.startswith("guard variable"):
            cur.append(("f", note))            # a function's address taken (a delegate, a registration)
        elif op in ("add", "ldr", "str", "ldrb", "strb", "ldrsw", "ldrh", "strh", "ldp", "stp"):
            cur.append(("d", re.sub(r"\+0x[0-9a-f]+$", "", note)))
    return out


# ---- Windows
W = None


def win_open():
    global W
    if W is None:
        from win_find import Finder
        W = Finder()
    return W


def win_part(ranges):
    f = win_open()
    out = {}
    rip = re.compile(r"\[rip ([+-]) (0x[0-9a-f]+)\]")
    for begin, end in ranges:
        toks = []
        for a, size, op, args in f.md.disasm_lite(bytes(f.img[begin:end]), begin):
            if op == "call" or op[0] == "j":
                if args.startswith("0x"):
                    t = int(args, 16)
                    if not begin <= t < end:
                        toks.append(("c", t))
                    continue
            m = rip.search(args)
            if not m:
                continue
            t = a + size + (int(m[2], 16) if m[1] == "+" else -int(m[2], 16))
            if f.text[0] <= t < f.text[1]:
                toks.append(("a", t))
                continue
            if not 0 < t < len(f.img) - 8:
                continue
            if op == "lea":
                v = f.vtable_name(t)
                if v:
                    toks.append(("v", re.sub(r"^\.\?A[VU](\w+)@@$", r"\1", v)))
                    continue
            if op == "lea" or (op.startswith("mov") and f.img[t - 1] == 0 and f.rdata[0] <= t < f.rdata[1]):   # a short text is copied by moves
                raw = bytes(f.img[t:t + 400])
                z = raw.find(b"\0")
                if z >= 4 and t >= f.rdata[0]:
                    try:
                        text = raw[:z].decode("utf-8")
                        if all(c >= " " or c in "\n\t\r" for c in text):
                            toks.append(("s", text[:CLIP]))
                            continue
                    except UnicodeDecodeError:
                        pass
            toks.append(("d", t))
        out[begin] = (end - begin, "", toks)
    return out


def win_functions():
    f = win_open()
    spans, i = [], 0
    while i < len(f.fn_begin):             # the unwind entries of one function, back to back
        begin, end = f.whole_function(f.fn_begin[i])
        spans.append((begin, end))
        i = max(i + 1, bisect.bisect_left(f.fn_begin, end))
    chunks = [spans[k:k + 2000] for k in range(0, len(spans), 2000)]
    out = {}
    with Pool() as pool:
        for part in pool.imap_unordered(win_part, chunks):
            out.update(part)
    # functions with no unwind entry (leaves): what is called or jumped to and is in none of the above
    starts = sorted(out)
    ends = [out[s][0] + s for s in starts]
    def inside(t):
        k = bisect.bisect_right(starts, t) - 1
        return k >= 0 and t < ends[k]
    leaves = {t for _, _, toks in out.values() for k, t in toks if k in "ca" and f.text[0] <= t < f.text[1] and not inside(t)}
    more = []
    for t in sorted(leaves):
        k = bisect.bisect_right(starts, t)
        stop = min(starts[k] if k < len(starts) else f.text[1], t + 0x400)
        end = f.img.find(b"\xcc\xcc", t, stop)
        more.append((t, end if end > 0 else stop))
    out.update(win_part(more))
    return out


# ---- matching
def run_match(mac, win, log=print):
    pair, how, back = {}, {}, {}                       # mac address -> windows rva, the evidence, and the reverse

    def accept(m, w, why):
        if m in pair or w in back or m not in mac or w not in win:
            return False
        pair[m], back[w], how[m] = w, m, why
        return True

    def strings(fn):
        return {t for k, t in fn[2] if k == "s"}

    # 1. strings only one function mentions, on both sides
    def owners(fns):
        own = collections.defaultdict(set)
        for a, fn in fns.items():
            for s in strings(fn):
                own[s].add(a)
        return own
    mo, wo = owners(mac), owners(win)
    votes = collections.defaultdict(float)
    for s, a in mo.items():
        b = wo.get(s)
        if b and len(a) <= 4 and len(b) <= 4:
            for x in a:
                for y in b:
                    votes[x, y] += 1 / (len(a) * len(b))
    take_best(votes, mac, win, pair, accept, 0.99, "strings")
    log(f"by strings: {len(pair)}")

    # 2. virtual tables with as many slots on both sides
    n = len(pair)
    for m, w, cls in vtable_pairs(mac, win):
        accept(m, w, f"vtable {cls}")
    log(f"by vtables: {len(pair) - n}")

    # 3. the calls of matched functions
    seen = {}
    for round_ in range(14):
        votes, n = collections.defaultdict(float), len(pair)
        for m, w in pair.items():
            for a, b, v in call_pairs(mac[m][2], win[w][2], pair, back):
                votes[a, b] += v
        take_best(votes, mac, win, pair, accept, 1.0 if round_ < 7 else 0.5, f"calls, round {round_ + 1}")
        log(f"by calls, round {round_ + 1}: {len(pair) - n}")
        if len(pair) - n < 20 and round_ > 7:
            break
    return pair, how


def keys(toks, table, known):
    """The call and string sequence, matched functions and strings as common keys, the rest as None."""
    out = []
    for k, t in toks:
        if k in "ca":
            out.append(((k, table(t)) if known(t) else None, (k, t)))
        elif k in "sv":
            out.append(((k, t), None))
    return out


def call_pairs(mt, wt, pair, back):
    a = keys(mt, lambda t: pair[t], lambda t: t in pair)
    b = keys(wt, lambda t: t, lambda t: t in back)
    if len(a) > 1500 or len(b) > 1500:
        return
    ka = [k if k else ("?m", i) for i, (k, _) in enumerate(a)]
    kb = [k if k else ("?w", i) for i, (k, _) in enumerate(b)]
    blocks = difflib.SequenceMatcher(None, ka, kb, autojunk=False).get_matching_blocks()
    pa = pb = 0
    total = sum(x.size for x in blocks)
    for x in blocks:
        ga = [t for k, t in a[pa:x.a] if k is None]
        gb = [t for k, t in b[pb:x.b] if k is None]
        if ga and len(ga) == len(gb) and len(ga) <= 6:
            edge = 1.0 if x.a - pa == x.b - pb == len(ga) else 0.6
            for p, q in zip(ga, gb):
                if p[0] == q[0]:
                    yield p[1], q[1], edge / math.sqrt(len(ga)) * (1.0 if total >= 2 else 0.6)
        pa, pb = x.a + x.size, x.b + x.size


def take_best(votes, mac, win, pair, accept, least, why):
    if not hasattr(take_best, "uses"):
        take_best.uses = [collections.Counter(t for fn in fns.values() for t in {t for k, t in fn[2] if k in "ca"}) for fns in (mac, win)]
    um, uw = take_best.uses

    def fit(m, w):
        sm, sw = mac[m][0], win[w][0]
        if mac[m][1].startswith("(import"): sm = sw
        r = math.log2((sm + 24) / (sw + 24))
        f = 1.0 if abs(r) < 1 else 0.7 if abs(r) < 2 else 0.25
        if abs(math.log2((um[m] + 2) / (uw[w] + 2))) > 3:      # called from many places on one side and few on the other
            f *= 0.3
        a = {t for k, t in mac[m][2] if k == "s"}
        b = {t for k, t in win[w][2] if k == "s"}
        if a and b:
            f *= 0.4 + 1.2 * len(a & b) / min(len(a), len(b)) if a & b else 0.2
        elif len(a) + len(b) > 1:
            f *= 0.5
        return f
    best_m, best_w, score = {}, {}, {}
    for (m, w), v in votes.items():
        if m in pair or m not in mac or w not in win:
            continue
        s = score[m, w] = v * fit(m, w)
        for d, k, o in ((best_m, m, w), (best_w, w, m)):
            top = d.setdefault(k, [0, None, 0])
            if s > top[0]:
                top[:] = [s, o, top[0]]
            elif s > top[2]:
                top[2] = s
    for m, (s, w, second) in sorted(best_m.items(), key=lambda t: -t[1][0]):
        if w is None or s < least * 0.7 or second > 0.6 * s or best_w[w][1] != m or best_w[w][2] > 0.6 * s:
            continue
        accept(m, w, f"{why} ({s:.1f})")


def vtable_pairs(mac, win):
    import numpy as np, gamepath, macho, sym
    f = win_open()
    mo = macho.MachO(gamepath.BINARY, "arm64")
    text = mo.section("__text")
    lo, hi = f.rdata
    words = np.frombuffer(f.img[lo:lo + ((hi - lo) // 4) * 4], dtype="<u4")
    rvas = lo + 4 * np.arange(len(words), dtype=np.int64)
    cols = {}
    for i in np.nonzero((words[:-5] == 1) & (words[5:] == rvas[:-5]))[0]:
        col = int(rvas[i])
        if f.u32(col + 4) == 0:
            name = f.cstr(f.u32(col + 0x0C) + 0x10)
            m = re.fullmatch(r"\.\?A[VU](\w+(?:@\w+)*)@@", name)
            if m:
                cols[f.base + col] = "::".join(reversed(m[1].split("@")))
    q = np.frombuffer(f.img[lo:lo + ((hi - lo) // 8) * 8], dtype="<u8")
    tables = {}
    for j in np.nonzero(np.isin(q, np.array(list(cols), dtype=np.uint64)))[0]:
        tables.setdefault(cols[int(q[j])], lo + 8 * int(j) + 8)
    starts = {}
    for a, t, s, n in sym.rows("arm64"):
        if n.startswith("vtable for ") and n[11:] in tables:
            starts[n[11:]] = (a, s)
    used_m, used_w = collections.Counter(), collections.Counter()
    found = []
    for cls, (a, size) in starts.items():
        ms = []
        for off in range(16, size, 8):
            kind, v = mo.pointer(a + off)
            if kind == "bind": ms.append(None)
            elif kind == "rebase" and text.addr <= v < text.addr + text.size: ms.append(v)
            else: break
        ws = f.slots(tables[cls])
        if len(ms) != len(ws) + 1 or not ws:
            continue
        for i in range(1, len(ws)):
            if ms[i + 1]:
                found.append((ms[i + 1], ws[i], cls))
    pairs = collections.defaultdict(set)
    rev = collections.defaultdict(set)
    for m, w, _ in found:
        pairs[m].add(w); rev[w].add(m)
    done = set()
    for m, w, cls in found:
        if len(pairs[m]) == 1 and len(rev[w]) == 1 and m not in done and m in mac:
            done.add(m)
            sm, sw = mac[m][0], win.get(w, (0,))[0]
            a = {t for k, t in mac[m][2] if k == "s"}
            b = {t for k, t in win[w][2] if k == "s"} if w in win else set()
            if abs(math.log2((sm + 24) / (sw + 24))) < 2 and not (len(a) > 1 and len(b) > 1 and not a & b):
                yield m, w, cls


def build():
    files = glob.glob(os.path.join(MAC, "**", "*.s"), recursive=True)
    mac = {}
    with Pool() as pool:
        for part in pool.imap_unordered(mac_file, files, 8):
            mac.update(part)
    by_name = collections.defaultdict(list)
    for a, fn in mac.items():
        by_name[fn[1]].append(a)
    for size, name, toks in mac.values():
        for i, (k, t) in enumerate(toks):
            if k == "f":
                hit = by_name.get(t, ())
                toks[i] = ("a", hit[0]) if len(hit) == 1 else ("d", t)
    for t in {t for fn in mac.values() for k, t in fn[2] if k == "c"} - set(mac):
        mac[t] = (12, f"(import stub {t:#x})", [])     # so that a library call is not taken for a function of the game's
    print(f"Mac: {len(mac)} functions")
    win = win_functions()
    print(f"Windows: {len(win)} functions", flush=True)
    pair, how = run_match(mac, win)
    with open(OUT, "wb") as out:
        pickle.dump((mac, win, pair, how), out, protocol=5)
    with open(AUTO, "w") as out:
        for m, w in sorted(pair.items(), key=lambda t: t[1]):
            out.write(f"{w:#x}\t{mac[m][1]}\t{how[m]}\n")
    print(f"matched {len(pair)} of the Mac's functions; {AUTO}")


def load():
    with open(OUT, "rb") as f:
        return pickle.load(f)


def one(mac, name):
    hits = [a for a, fn in mac.items() if fn[1] == name] or [a for a, fn in mac.items() if fn[1].startswith(name)]
    if len(hits) != 1:
        sys.exit(f"{len(hits)} Mac functions are called that:\n" + "\n".join(f"  {a:#x} {mac[a][1][:160]}" for a in hits[:20]))
    return hits[0]


def rank(sets_mac, seen, label, names, top=8):
    """Windows things by how well the set of matched functions that use them is the Mac thing's."""
    n = len(sets_mac)
    rows = []
    for w, users in seen.items():
        both = len(users & sets_mac)
        if both:
            rows.append((both / (len(users | sets_mac)), both, len(users), w))
    rows.sort(reverse=True)
    print(f"  {label}: {n} matched function(s) on the Mac")
    for s, both, total, w in rows[:top]:
        print(f"    {w:#x}  score {s:.2f}  ({both} of the {n}; {total} matched functions use it)  {names(w)}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("cmd", choices=["build", "find", "who", "data", "side"])
    ap.add_argument("name", nargs="?", default="")
    a = ap.parse_args()
    if a.cmd == "build":
        return build()
    if a.cmd == "find":
        n = 0
        for line in open(AUTO):
            if re.search(a.name, line.split("\t")[1]):
                print(line.rstrip())
                n += 1
        print(f"{n} matched")
        return
    mac, win, pair, how = load()
    back = {w: m for m, w in pair.items()}
    def named(w): return mac[back[w]][1][:90] if w in back else f"(unmatched, {win[w][0] if w in win else 0:#x} bytes)"
    if a.cmd == "data":
        users = {m for m in pair if any(k in "dv" and t == a.name for k, t in mac[m][2])}
        seen = collections.defaultdict(set)
        for m, w in pair.items():
            for k, t in win[w][2]:
                if k == "d":
                    seen[t].add(m)
        rank(users, seen, a.name, lambda w: "")
        return
    m = one(mac, a.name)
    print(f"{mac[m][1]}  Mac {m:#x}, {mac[m][0]:#x} bytes: " + (f"MATCHED {pair[m]:#x} ({win[pair[m]][0]:#x} bytes) by {how[m]}" if m in pair else "not matched"))
    if a.cmd == "who":
        callers = {x for x in pair if any(k == "c" and t == m for k, t in mac[x][2])}
        seen = collections.defaultdict(set)
        for x in callers:
            for k, t in win[pair[x]][2]:
                if k == "c":
                    seen[t] = set()
        for x, w in pair.items():
            for k, t in win[w][2]:
                if k == "c" and t in seen:
                    seen[t].add(x)
        rank(callers, seen, "called by", named)
        callees = {t for k, t in mac[m][2] if k == "c" and t in pair}
        score = collections.defaultdict(set)
        for w, fn in win.items():
            for k, t in fn[2]:
                if k == "c" and back.get(t) in callees:
                    score[w].add(back[t])
        rows = sorted(((len(s), w) for w, s in score.items() if w not in back or back[w] == m), reverse=True)
        print(f"  calls: {len(callees)} matched function(s) on the Mac")
        for n, w in rows[:8]:
            print(f"    {w:#x}  calls {n} of them; {win[w][0]:#x} bytes  {named(w)}")
    elif m in pair:
        def show(k, t, w):
            if k == "c": return f"call {t:#x} " + (named(t) if w else mac[t][1][:90] + ("" if t in pair else "  (unmatched)") if t in mac else "?")
            return f"{k} {t:#x}" if isinstance(t, int) else f"{k} {t!r}"
        print("--- Mac"); print("\n".join("  " + show(k, t, False) for k, t in mac[m][2][:150]))
        print("--- Windows"); print("\n".join("  " + show(k, t, True) for k, t in win[pair[m]][2][:150]))


if __name__ == "__main__":
    main()
