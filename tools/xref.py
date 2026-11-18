"""Who uses a function: every direct call or tail call to it in the game's code, and every vtable slot holding it.

  uv run tools/xref.py CApplication::UpdateOneFrame        name resolved as in disasm.py (must be one function)
  uv run tools/xref.py 0x106622cdc
  uv run tools/xref.py NAME -n 200                         show more callers (default 60)

Needs `sym.py dump` first; arm64 only. What it cannot see: calls through a pointer (std::function, a virtual call:
look the slot up with vtable.py instead) and callers of a folded body (thousands of unrelated functions share the
address of every trivial one, so "callers" there means callers of any of them)."""
import argparse, bisect, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import gamepath, macho, sym
from disasm import Table, resolve


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("name")
    ap.add_argument("-n", "--limit", type=int, default=60)
    a = ap.parse_args()
    mo = macho.MachO(gamepath.BINARY, "arm64")
    target, _ = resolve(a.name, "arm64")
    table = Table("arm64")
    print(f"=== {target:#x}  {table.at(target)}")
    text = mo.section("__text")
    code = np.frombuffer(mo.read(text.addr, text.size), dtype="<u4")
    pcs = text.addr + 4 * np.arange(len(code), dtype=np.int64)
    # b (0x14000000) and bl (0x94000000): a signed 26-bit word offset from the instruction
    is_branch = (code & 0x7C000000) == 0x14000000
    off = (code & 0x03FFFFFF).astype(np.int64)
    off = np.where(off & 0x02000000, off - 0x04000000, off) * 4
    hits = np.nonzero(is_branch & (pcs + off == target))[0]
    funcs = {}
    for i in hits:
        pc = int(pcs[i])
        j = bisect.bisect_right(table.addrs, pc) - 1
        f = table.addrs[j]
        kind = "call" if int(code[i]) >> 31 else "jump"
        funcs.setdefault(f, []).append(f"{kind} at +{pc - f:#x}")
    own = [f for f in funcs if f == target]
    print(f"{len(hits)} direct call or jump site(s) in {len(funcs)} function(s)" + (" (one is the function itself)" if own else ""))
    for f in sorted(funcs)[:a.limit]:
        print(f"  {f:x}  {table.best[f]}   [{', '.join(funcs[f][:4])}{', ...' if len(funcs[f]) > 4 else ''}]")
    if len(funcs) > a.limit:
        print(f"  ... {len(funcs) - a.limit} more (-n to raise)")
    # vtable slots: pointers in __DATA_CONST,__const are chained-fixup rebases whose low 36 bits are the target's
    # offset from the image base (format DYLD_CHAINED_PTR_64_OFFSET; the top bit marks an import instead)
    const = next(s for s in mo.sections if s.name == "__const" and s.seg == "__DATA_CONST")
    words = np.frombuffer(mo.read(const.addr, const.size & ~7), dtype="<u8")
    want = np.uint64(target - mo.image_base)
    slots = np.nonzero(((words >> np.uint64(63)) == 0) & ((words & np.uint64(0xFFFFFFFFF)) == want))[0]
    print(f"{len(slots)} pointer(s) to it in constant data (vtable slots, mostly)")
    for i in slots[:a.limit]:
        addr = const.addr + 8 * int(i)
        print(f"  {addr:x}  {table.at(addr)}")
    if len(slots) > a.limit:
        print(f"  ... {len(slots) - a.limit} more")


if __name__ == "__main__":
    main()
