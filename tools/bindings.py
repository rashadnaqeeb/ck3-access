"""Every name of the game the mod's source asks the loader for, checked against the binary: does it exist, what is
it, and for a function, how must it be called (`disasm.py`'s entry line). Run it after adding a binding and after
a game patch; a function that READS x8 must be bound as returning a struct, and one that reads fewer registers
than the binding passes is probably static.

  uv run tools/bindings.py            every binding in src/ and probes/
  uv run tools/bindings.py src/game   only the files under a path"""
import os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import disasm, sym

NAME = re.compile(r'"(_{1,2}[A-Za-z_][A-Za-z0-9_]*)"')


def main():
    where = sys.argv[1] if len(sys.argv) > 1 else ""
    roots = [os.path.join(sym.ROOT, where)] if where else [os.path.join(sym.ROOT, d) for d in ("src", "probes")]
    asked = {}                                   # mangled -> files
    for root in roots:
        for folder, _, files in os.walk(root):
            for f in files:
                if not f.endswith((".cpp", ".h")):
                    continue
                path = os.path.join(folder, f)
                for m in NAME.finditer(open(path, errors="replace").read()):
                    if m.group(1).startswith(("__Z", "_SDL", "_Localize")):
                        asked.setdefault(m.group(1), set()).add(os.path.relpath(path, sym.ROOT))
    p = sym.need("arm64")
    found = {}
    with open(p["syms"]) as plain, open(p["mangled"]) as raw:
        for line, m in zip(plain, raw):
            addr, mangled = m.rstrip("\n").split("\t", 1)
            if mangled in asked and mangled not in found:
                _, t, size, name = line.rstrip("\n").split("\t", 3)
                found[mangled] = (int(addr, 16), t, name)
    d = disasm.Disassembler("arm64")
    for mangled in sorted(asked, key=lambda k: (sorted(asked[k])[0], k)):
        files = ", ".join(sorted(asked[mangled]))
        if mangled not in found:
            print(f"not in the game's own symbol table (another library's, or a name built from pieces): {mangled}\n         {files}")
            continue
        addr, t, name = found[mangled]
        print(f"{addr:x}  {name[:150]}\n         {files}")
        if t in "tT":
            print(f"         entry: {d.entry(addr)}")
        else:
            print("         data (a typeinfo, a vtable or a global)")


if __name__ == "__main__":
    main()
