"""A class's virtual table, slot by slot, with the real name of the function in each slot.

  uv run tools/vtable.py CPdxGuiWidget           every slot: index, byte offset, address, function
  uv run tools/vtable.py CPdxGuiTextbox GetText  only the slots whose line contains the text

Needs `sym.py dump` first. The byte offset is what a virtual call site uses (`ldr x8, [x0]` then
`ldr x9, [x8, #offset]`). A class with several bases has several tables in a row, one per base subobject; each
starts with its "offset to top" and typeinfo entries, printed as a heading. Pointers in the file are chained-fixup
encoded (macho.py decodes them), so a plain hex dump of a vtable shows nonsense.

Identical function bodies are folded by the linker, so a slot holding a trivial body (return, return false) shares
its address with thousands of unrelated names. Such a slot shows the names that belong to a class in this table
when there are any, and otherwise only says how many names are folded there: the slot's real method is then not
recoverable from this table alone (look at a subclass that overrides it, or at the slot's callers).

The slot ORDER is the Itanium ABI's (declaration order, two destructor slots). MSVC lays the Windows build's tables
out by its own rules (one destructor slot, overloads grouped in reverse), so an index here is not the Windows index:
match by walking both tables in order (docs/platforms.md)."""
import argparse, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gamepath, macho, sym


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("name")
    ap.add_argument("filter", nargs="?", default="")
    ap.add_argument("--arch", default="arm64", choices=sorted(macho.CPU))
    a = ap.parse_args()
    want = f"vtable for {a.name}"
    mo = macho.MachO(gamepath.BINARY, a.arch)
    text = mo.section("__text")
    hit = next(((addr, size) for addr, t, size, n in sym.rows(a.arch) if n == want), None)
    if hit is None:
        sys.exit(f"no symbol named '{want}' (try `sym.py find 'vtable for .*{a.name}'`)")
    addr, size = hit
    slots = [mo.pointer(addr + off) for off in range(0, size, 8)]
    targets = {v for k, v in slots if k == "rebase"}
    names = {}
    for sa, t, _, n in sym.rows(a.arch):
        if sa in targets and not sym.COLD.search(n):
            names.setdefault(sa, []).append(n)
    # the classes this table's own (unfolded) slots name: the class and the bases it inherits from
    family = {a.name}
    for v in targets:
        ns = names.get(v, [])
        if len(ns) == 1:
            m = re.match(r"(?:non-virtual thunk to )?([\w:<>, ]+?)::~?\w+\(", ns[0])
            if m:
                family.add(m.group(1))

    def label(v):
        ns = names.get(v, [])
        if len(ns) <= 1:
            return ns[0] if ns else hex(v)
        own = [n for n in ns if any(n.startswith(c + "::") for c in family)]
        if own:
            return " / ".join(sorted(own)[:4]) + f"   ({len(ns)} names folded here)"
        return f"(folded body shared by {len(ns)} names, e.g. {min(ns, key=len)})"

    print(f"=== {want}  at {addr:#x}, {size // 8} entries")
    index, point = 0, addr                      # point: the current table's address point (what an object's vptr holds)
    for i, (kind, value) in enumerate(slots):
        here = addr + 8 * i
        if kind == "rebase" and text.addr <= value < text.addr + text.size:
            line = f"  [{index:3}] +{here - point:#06x}  {value:x}  {label(value)}"
        elif kind == "bind" and not value.startswith("__ZTI"):
            line = f"  [{index:3}] +{here - point:#06x}  import {value}"
        elif kind in ("rebase", "bind"):        # the typeinfo pointer: the table proper starts after it
            print(f"   typeinfo: {value if kind == 'bind' else ' / '.join(names.get(value, [hex(value)]))}")
            index, point = 0, here + 8
            continue
        else:
            signed = value - (1 << 64) if value >> 63 else value
            print(f"-- table for the subobject at offset {-signed} (offset to top {signed})")
            continue
        index += 1
        if a.filter in line:
            print(line)


if __name__ == "__main__":
    main()
