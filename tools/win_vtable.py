"""A class's virtual table in the WINDOWS ck3.exe, slot by slot, beside the Mac build's table for the same class.
The Windows exe has no function names, only class names (RTTI); the Mac build names every slot. Walking the two
tables together is how a Windows vtable index (and, through small getters, a Windows member offset) is found.

  uv run tools/win_vtable.py CPdxGuiTextWidget            Windows slots with the Mac name beside each
  uv run tools/win_vtable.py CPdxGuiTextWidget GetText    only the lines containing the text
  uv run tools/win_vtable.py CPdxGuiTextWidget --shift 0  pair Windows slot i with Mac slot i + shift (default: auto)

The exe is build/windows/ck3.exe (or CK3ACCESS_WIN_EXE). Needs `sym.py dump` for the Mac side.

How the pairing works: the Itanium ABI (Mac) gives a class two destructor slots where MSVC gives one, and otherwise
both follow declaration order, so past the destructor Windows slot i is Mac slot i + 1. That holds as long as the
class has no overloaded virtual functions (MSVC groups overloads together, in reverse) and no platform-only
virtuals. The "shape" columns are the check: a slot whose body is trivial on both sides (returns this+offset, loads a
member, returns a constant) must be the same KIND of trivial on both, and the size columns should rise and fall
together. A line marked "!!" disagrees: from there on the pairing is suspect until the two tables re-align.
The offsets inside the shapes are each platform's own (the Windows one is the real Windows member offset)."""
import argparse, bisect, os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import capstone, numpy as np, pefile

EXE = os.environ.get("CK3ACCESS_WIN_EXE") or os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "windows", "ck3.exe")


class WinExe:
    def __init__(self, path=EXE):
        self.pe = pefile.PE(path, fast_load=True)
        self.img = self.pe.get_memory_mapped_image()
        self.base = self.pe.OPTIONAL_HEADER.ImageBase
        sec = {s.Name.rstrip(b"\0").decode(): s for s in self.pe.sections}
        self.text = (sec[".text"].VirtualAddress, sec[".text"].VirtualAddress + sec[".text"].Misc_VirtualSize)
        self.rdata = (sec[".rdata"].VirtualAddress, sec[".rdata"].VirtualAddress + sec[".rdata"].Misc_VirtualSize)
        p = sec[".pdata"]                      # RUNTIME_FUNCTION {begin, end, unwind}: exact extents of non-leaf functions
        fn = np.frombuffer(self.img[p.VirtualAddress:p.VirtualAddress + (p.Misc_VirtualSize // 12) * 12], dtype="<u4").reshape(-1, 3)
        fn = fn[fn[:, 0] != 0]
        self.fn_begin = fn[:, 0].tolist()
        self.fn_end = fn[:, 1].tolist()
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)

    def u32(self, rva): return struct.unpack_from("<I", self.img, rva)[0]
    def u64(self, rva): return struct.unpack_from("<Q", self.img, rva)[0]

    def cstr(self, rva):
        end = self.img.find(b"\0", rva, rva + 600)
        return self.img[rva:end].decode("ascii", "replace")

    def vtables(self, cls):
        """[(vtable rva, subobject offset)] for a class, by its RTTI name. Offset 0 is the primary table."""
        want = [f".?AV{cls}@@", f".?AU{cls}@@"]
        lo, hi = self.rdata
        words = np.frombuffer(self.img[lo:lo + ((hi - lo) // 4) * 4], dtype="<u4")
        rvas = lo + 4 * np.arange(len(words), dtype=np.int64)
        # a Complete Object Locator: signature 1, and its self-RVA field (+0x14) equal to its own RVA
        cand = np.nonzero((words[:-5] == 1) & (words[5:] == rvas[:-5]))[0]
        cols = {}
        for i in cand:
            col = int(rvas[i])
            td = self.u32(col + 0x0C)
            if 0 < td < len(self.img) - 0x20 and self.cstr(td + 0x10) in want:
                cols[self.base + col] = self.u32(col + 4)
        out = []
        q = np.frombuffer(self.img[lo:lo + ((hi - lo) // 8) * 8], dtype="<u8")
        for va, off in cols.items():
            for j in np.nonzero(q == np.uint64(va))[0]:
                out.append((lo + 8 * int(j) + 8, off))
        return sorted(out, key=lambda t: t[1])

    def slots(self, vt):
        out = []
        while True:
            v = self.u64(vt + 8 * len(out)) - self.base
            if not (self.text[0] <= v < self.text[1]):
                return out
            out.append(v)

    def size(self, rva):
        i = bisect.bisect_right(self.fn_begin, rva) - 1
        return self.fn_end[i] - rva if i >= 0 and self.fn_begin[i] == rva else 0

    def shape(self, rva):
        ins = list(self.md.disasm(bytes(self.img[rva:rva + 48]), rva))[:4]
        while ins and ins[0].mnemonic == "jmp" and ins[0].op_str.startswith("0x"):    # an incremental-link thunk
            rva = int(ins[0].op_str, 16)
            ins = list(self.md.disasm(bytes(self.img[rva:rva + 48]), rva))[:4]
        if not ins: return ""
        a = ins[0]
        nxt = ins[1].mnemonic if len(ins) > 1 else ""
        if a.mnemonic == "ret": return "nothing"
        if nxt != "ret": return ""
        if a.mnemonic == "lea" and a.op_str.startswith("rax, [rcx"): return "this" + a.op_str[9:-1].replace(" ", "")
        if a.mnemonic in ("mov", "movzx", "movsxd", "movss", "movsd") and "[rcx" in a.op_str: return "load " + a.op_str.split("[rcx")[1].rstrip("]").replace(" ", "")
        if a.mnemonic == "xor": return "const 0"
        if a.mnemonic == "mov" and "," in a.op_str and not "[" in a.op_str: return "const " + a.op_str.split(",")[1].strip()
        return ""


def mac_slots(cls):
    """[(index, address, size, shape, name)] of the Mac class's primary table."""
    import gamepath, macho, sym
    mo = macho.MachO(gamepath.BINARY, "arm64")
    text = mo.section("__text")
    want = f"vtable for {cls}"
    hit = next(((a, s) for a, t, s, n in sym.rows("arm64") if n == want), None)
    if hit is None:
        return None
    addr, size = hit
    targets = []
    for off in range(16, size, 8):
        kind, v = mo.pointer(addr + off)
        if kind == "bind":
            targets.append(None)               # a pure virtual: imported __cxa_pure_virtual
        elif kind == "rebase" and text.addr <= v < text.addr + text.size:
            targets.append(v)
        else:
            break                              # the next subobject's table
    wanted = {t for t in targets if t}
    names, sizes = {}, {}
    for a, t, s, n in sym.rows("arm64"):
        if a in wanted and not sym.COLD.search(n):
            names.setdefault(a, []).append(n)
            sizes[a] = max(sizes.get(a, 0), s)
    md = capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM)

    def shape(a):
        ins = list(md.disasm(mo.read(a, 12), a))[:3]
        if not ins: return ""
        x = ins[0]
        if x.mnemonic == "ret": return "nothing"
        if len(ins) < 2 or ins[1].mnemonic != "ret": return ""
        if x.mnemonic == "add" and x.op_str.startswith("x0, x0, #"): return "this+" + x.op_str[9:]
        if x.mnemonic.startswith("ldr") and "[x0" in x.op_str: return "load " + x.op_str.split("[x0")[1].rstrip("]").replace(", #", "+").replace(" ", "") if ", #" in x.op_str else "load +0"
        if x.mnemonic in ("mov", "movz") and "#" in x.op_str and x.op_str.split(",")[0] in ("w0", "x0"): return "const " + x.op_str.split("#")[1]
        return ""

    out = []
    for i, t in enumerate(targets):
        if t is None:
            out.append((i, 0, 0, "", "(pure virtual)"))
            continue
        ns = names.get(t, [])
        own = [n for n in ns if "::" in n and not n.startswith("std::")]
        label = ns[0] if len(ns) == 1 else (f"(folded, {len(ns)} names)" if len(ns) > 6 else " / ".join(sorted(ns)[:3]))
        if len(ns) > 6:
            mine = [n for n in ns if n.startswith(("CPdxGui", cls))]
            if 0 < len(mine) <= 4: label = " / ".join(sorted(mine)) + f"  (folded, {len(ns)} names)"
        out.append((i, t, sizes.get(t, 0), shape(t), label))
    return out


def kind(shape):
    return shape.split(" ")[0].split("+")[0] if shape else ""


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("cls")
    ap.add_argument("filter", nargs="?", default="")
    ap.add_argument("--shift", type=int, default=None)
    a = ap.parse_args()
    w = WinExe()
    vts = w.vtables(a.cls)
    if not vts:
        sys.exit(f"no RTTI class named {a.cls} in {EXE}")
    vt = vts[0][0]
    win = w.slots(vt)
    print(f"=== Windows: {a.cls} vtable RVA {vt:#x}, {len(win)} slots" + (f" (+{len(vts) - 1} more table(s) for other base subobjects)" if len(vts) > 1 else ""))
    mac = mac_slots(a.cls)
    if mac is None:
        print("(no Mac vtable of that name)")
    shift = a.shift
    if mac is not None and shift is None:
        shift = 1 if len(mac) == len(win) + 1 else 0
    if mac is not None:
        print(f"=== Mac: {len(mac)} slots; pairing Windows slot i with Mac slot i + {shift}"
              + ("" if len(mac) == len(win) + shift else f"   !! COUNTS DISAGREE ({len(win)} + {shift} != {len(mac)})"))
    bad = 0
    for i, rva in enumerate(win):
        ws, wsz = w.shape(rva), w.size(rva)
        line = f"  win[{i:3}] +{8 * i:#06x} {rva:#9x} {wsz:5x} {ws:14}"
        if mac is not None and 0 <= i + shift < len(mac):
            mi, maddr, msz, ms, name = mac[i + shift]
            flag = "  "
            if ws and ms and kind(ws) != kind(ms): flag = "!!"
            if (wsz == 0) != (msz <= 16) and not ("folded" in name): flag = flag if flag == "!!" else " ?"
            bad += flag == "!!"
            line += f" {flag} mac[{mi:3}] {msz:5x} {ms:12} {name}"
        if a.filter in line:
            print(line)
    if mac is not None:
        print(f"{bad} slot(s) whose trivial shapes disagree" + ("" if bad else ": the pairing is consistent wherever it can be checked"))


if __name__ == "__main__":
    main()
