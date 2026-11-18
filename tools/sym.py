"""The game's own symbol table as searchable text. The Mac binary is not stripped: every function, vtable, typeinfo
and global has its real C++ name, and the debug map says which source file each function came from and how long it is.

  uv run tools/sym.py dump                      write build/symbols/<arch>.*.tsv (about 15 s; rerun after a game patch)
  uv run tools/sym.py find REGEX [-t tT] [-n 60] [-c] [-i]   search demangled names (-t: nm type letters, -c: count
                                                only, -i: ignore case)
  uv run tools/sym.py mangled NAME              the mangled names (what the mod's binding asks the loader for) of the
                                                symbols whose demangled name contains NAME, with addresses
  uv run tools/sym.py class NAME                a class's vtable, typeinfo and member functions
  uv run tools/sym.py src REGEX                 functions by source file or object (pdx_gui_widget, libpdx_input)
  uv run tools/sym.py info                      which game build the dump was made from

Add --arch x86_64 for the Intel slice (default arm64). The dumps are derived from Paradox's binary: build/ is
gitignored, never commit them. The .tsv files are plain text on purpose, so grep works on them too:
  <arch>.tsv          address, type letter (as nm: t/T code, s/S const data, d/D data, b/B bss), size, demangled name
  <arch>.mangled.tsv  address, mangled name (what dlsym-style lookups and the loader use)
  <arch>.sources.tsv  address, size, object file, source file, demangled name (functions the debug map covers)
Stdlib only; needs c++filt (Xcode command line tools)."""
import argparse, os, re, subprocess, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gamepath, macho

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "build", "symbols")
COLD = re.compile(r" \(\.cold(\.\d+)?\)$")


def paths(arch):
    return {k: os.path.join(OUT, f"{arch}{ext}") for k, ext in
            (("syms", ".tsv"), ("mangled", ".mangled.tsv"), ("sources", ".sources.tsv"), ("info", ".info.txt"))}


def stamp():
    st = os.stat(gamepath.BINARY)
    return f"{st.st_size} {int(st.st_mtime)}"


def demangle(names):
    p = subprocess.run(["c++filt"], input="\n".join(names), capture_output=True, text=True, check=True)
    out = p.stdout.split("\n")
    if len(out) < len(names):
        raise RuntimeError(f"c++filt returned {len(out)} lines for {len(names)} names")
    return out[:len(names)]


def dump(arch):
    mo = macho.MachO(gamepath.BINARY, arch)
    letters = {}
    for i, s in enumerate(mo.sections, 1):
        letters[i] = "t" if s.name == "__text" else "b" if s.name in ("__bss", "__common", "__thread_bss") else \
            "d" if s.name in ("__data", "__thread_data", "__thread_vars") else "s"
    ends = sorted(s.addr + s.size for s in mo.sections)
    syms, funcs = [], {}                       # (addr, letter, mangled); (addr, mangled) -> (size, object, source)
    objects, sources = [], []
    src_dir = src = obj = None
    pending = None
    for name, typ, sect, _, value in mo.symbols():
        if typ & macho.N_STAB:
            if typ == macho.N_SO:
                if not name:
                    src_dir = src = None
                elif name.endswith("/"):
                    src_dir = name
                else:
                    sources.append((src_dir or "") + name)
                    src = len(sources) - 1
            elif typ == macho.N_OSO:
                objects.append(name)
                obj = len(objects) - 1
            elif typ == macho.N_FUN:
                if name:
                    pending = (value, name)
                elif pending:
                    funcs[pending] = (value, obj, src)
                    pending = None
            continue
        if typ & macho.N_TYPE != macho.N_SECT:
            continue                           # undefined (imports) and absolute symbols have no address here
        letter = letters.get(sect, "s")
        syms.append((value, letter.upper() if typ & macho.N_EXT else letter, name))
    syms.sort()
    # size: the debug map's when it has one, else the gap to the next symbol (or the section's end)
    addrs = sorted({a for a, _, _ in syms} | set(ends))
    nxt = {a: b for a, b in zip(addrs, addrs[1:])}
    dem = demangle([n for _, _, n in syms])
    os.makedirs(OUT, exist_ok=True)
    p = paths(arch)
    with open(p["syms"], "w") as fs, open(p["mangled"], "w") as fm, open(p["sources"], "w") as fo:
        for (addr, letter, name), d in zip(syms, dem):
            known = funcs.get((addr, name))
            size = known[0] if known else nxt.get(addr, addr) - addr
            fs.write(f"{addr:x}\t{letter}\t{size:x}\t{d}\n")
            fm.write(f"{addr:x}\t{name}\n")
            if known:
                o = objects[known[1]] if known[1] is not None else ""
                s = sources[known[2]] if known[2] is not None else ""
                fo.write(f"{addr:x}\t{size:x}\t{o}\t{s}\t{d}\n")
    info = gamepath.build_info()
    with open(p["info"], "w") as f:
        f.write(f"binary: {gamepath.BINARY}\nstamp: {stamp()}\narch: {arch}\nuuid: {mo.uuid}\n")
        f.write("".join(f"{k}: {v}\n" for k, v in info.items()))
        f.write(f"symbols: {len(syms)}\nfunctions with source and size: {len(funcs)}\nobject files: {len(objects)}\n"
                f"source files: {len(set(sources))}\n")
    print(open(p["info"]).read(), end="")


def need(arch):
    p = paths(arch)
    if not os.path.isfile(p["info"]):
        sys.exit(f"no dump for {arch}: run `uv run tools/sym.py dump" + (f" --arch {arch}`" if arch != "arm64" else "`"))
    m = re.search(r"^stamp: (.*)$", open(p["info"]).read(), re.M)
    if os.path.isfile(gamepath.BINARY) and m and m.group(1) != stamp():
        print("WARNING: the game binary changed since this dump (a game patch?): rerun `sym.py dump`", file=sys.stderr)
    return p


def rows(arch):
    """(address, type letter, size, demangled name) for every symbol, in address order."""
    with open(need(arch)["syms"]) as f:
        for line in f:
            a, t, s, name = line.rstrip("\n").split("\t", 3)
            yield int(a, 16), t, int(s, 16), name


def find(arch, pattern, types, limit, count_only, ignore_case=False):
    rx = re.compile(pattern, re.IGNORECASE if ignore_case else 0)
    n = 0
    with open(need(arch)["syms"]) as f:
        for line in f:
            a, t, s, name = line.rstrip("\n").split("\t", 3)
            if (types and t not in types) or not rx.search(name):
                continue
            n += 1
            if not count_only and n <= limit:
                print(f"{a}  {t}  {int(s, 16):6x}  {name}")
    print(f"{n} match(es)" + (f", first {limit} shown (-n to raise)" if n > limit and not count_only else ""))


def mangled(arch, needle):
    """The two dumps list the same symbols in the same order: read them side by side."""
    p = need(arch)
    n = 0
    with open(p["syms"]) as plain, open(p["mangled"]) as raw:
        for line, m in zip(plain, raw):
            a, t, s, name = line.rstrip("\n").split("\t", 3)
            if needle not in name or COLD.search(name):
                continue
            ma, mname = m.rstrip("\n").split("\t", 1)
            if ma != a:
                sys.exit("the two dumps are out of step: rerun `sym.py dump`")
            n += 1
            if n <= 40:
                print(f"{a}  {t}  {mname}\n            {name[:200]}")
    print(f"{n} match(es)" + (", first 40 shown" if n > 40 else ""))


def klass(arch, name):
    prefix = name + "::"
    meta, methods = [], {}
    for addr, t, size, d in rows(arch):
        if d in (f"vtable for {name}", f"typeinfo for {name}", f"typeinfo name for {name}", f"VTT for {name}"):
            meta.append(f"{addr:x}  {t}  {size:6x}  {d}")
        elif t in "tT" and d.startswith(prefix) and not COLD.search(d):
            methods.setdefault(d, (addr, size))
    print("\n".join(meta) if meta else f"(no vtable or typeinfo named {name})")
    print(f"{len(methods)} member function(s) with their own symbol (inlined ones have none):")
    for d in sorted(methods):
        addr, size = methods[d]
        print(f"{addr:x}  {size:6x}  {d}")


def src(arch, pattern):
    rx = re.compile(pattern)
    n = 0
    last = None
    with open(need(arch)["sources"]) as f:
        for line in f:
            a, s, o, sf, name = line.rstrip("\n").split("\t", 4)
            if not (rx.search(o) or rx.search(sf)):
                continue
            n += 1
            if (o, sf) != last:
                last = (o, sf)
                print(f"== {sf or '(no source recorded)'}   [{o}]")
            print(f"{a}  {int(s, 16):6x}  {name}")
    print(f"{n} function(s)")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--arch", default="arm64", choices=sorted(macho.CPU))
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("dump")
    sub.add_parser("info")
    f = sub.add_parser("find")
    f.add_argument("regex")
    f.add_argument("-t", "--types", default="")
    f.add_argument("-n", "--limit", type=int, default=60)
    f.add_argument("-c", "--count", action="store_true")
    f.add_argument("-i", "--ignore-case", action="store_true")
    g = sub.add_parser("mangled")
    g.add_argument("name")
    c = sub.add_parser("class")
    c.add_argument("name")
    s = sub.add_parser("src")
    s.add_argument("regex")
    a = ap.parse_args()
    if a.cmd == "dump":
        dump(a.arch)
    elif a.cmd == "info":
        print(open(need(a.arch)["info"]).read(), end="")
    elif a.cmd == "find":
        find(a.arch, a.regex, a.types, a.limit, a.count, a.ignore_case)
    elif a.cmd == "mangled":
        mangled(a.arch, a.name)
    elif a.cmd == "class":
        klass(a.arch, a.name)
    elif a.cmd == "src":
        src(a.arch, a.regex)


if __name__ == "__main__":
    main()
