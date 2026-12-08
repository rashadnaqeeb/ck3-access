"""Finding things in the WINDOWS ck3.exe, which has no names: by the strings code mentions, by who refers to what,
and by reading a function with every call, string and vtable it touches annotated. The Mac build says what a thing
is called and what it does (tools/disasm.py); this finds the same thing in the Windows program file
(docs/platforms.md, "Getting a Windows table from the Mac's names").

  uv run tools/win_find.py str "Name: %s"        where the text is, and every function that refers to it
  uv run tools/win_find.py ref 0x4049660          everything that refers to an RVA: calls, jumps, address-takes, and
                                                  vtable slots that hold it (with the class)
  uv run tools/win_find.py fn 0x4049660 [-n 80]   the function at (or containing) an RVA, whole, annotated
  uv run tools/win_find.py bytes "66 83 8. d0 00 00 00 01"   every place the code has these bytes ("." = any nibble)
  uv run tools/win_find.py vt CPdxGuiWidget [N]   a class's primary vtable: slot, RVA, size (slot N only when given)
  uv run tools/win_find.py name 0x4049660 "CPdxGuiWidget::GetWidgetInfo" "how it was found"
                                                  remember a name for an RVA (build/windows/names.tsv, not in the repo);
                                                  `fn` then shows it at every call

All addresses are RVAs (offsets from the image's start), which is what src/win/game_binding.cpp stores. Function
extents come from the exe's own unwind table (.pdata), so `fn` prints exactly one function. The exe is
build/windows/ck3.exe (or CK3ACCESS_WIN_EXE)."""
import argparse, bisect, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from win_vtable import WinExe, EXE

NAMES = os.path.join(os.path.dirname(EXE), "names.tsv")
AUTO = os.path.join(os.path.dirname(EXE), "auto-names.tsv")     # tools/win_match.py's, shown as "~name (evidence)"


class Finder(WinExe):
    def __init__(self):
        super().__init__()
        self.names = {}
        if os.path.isfile(AUTO):
            for line in open(AUTO):
                parts = line.rstrip("\n").split("\t")
                if len(parts) == 3:
                    self.names[int(parts[0], 16)] = f"~{parts[1][:110]} ({parts[2]})"
        if os.path.isfile(NAMES):
            for line in open(NAMES):
                parts = line.rstrip("\n").split("\t")
                if len(parts) >= 2:
                    self.names[int(parts[0], 16)] = parts[1]
        self._text = np.frombuffer(self.img, dtype=np.uint8, count=self.text[1] - self.text[0], offset=self.text[0])
        self._vt_names = None

    # ---- who refers to an address ----
    def refs(self, target):
        """[(site rva, kind)]: every place in the code whose 4 bytes are a relative offset to `target`."""
        lo, hi = self.text
        raw = self.img[lo:hi]
        out = []
        for shift in range(4):
            n = (len(raw) - shift) // 4
            disp = np.frombuffer(raw, dtype="<i4", count=n, offset=shift).astype(np.int64)
            pos = lo + shift + 4 * np.arange(n, dtype=np.int64)        # rva of the 4 displacement bytes
            for extra in (0, 1, 4):                                    # an immediate may follow the displacement
                for i in np.nonzero(pos + 4 + extra + disp == target)[0]:
                    site = int(pos[i])
                    op = self.img[site - 1]
                    op2 = self.img[site - 2]
                    if extra == 0 and op == 0xE8: kind = "call"
                    elif extra == 0 and op == 0xE9: kind = "jmp"
                    elif extra == 0 and op2 == 0x0F and 0x80 <= op <= 0x8F: kind = "jcc"
                    elif (op & 0xC7) == 0x05: kind = "address" if extra == 0 else f"address (+imm{extra})"
                    else: continue
                    out.append((site, kind))
        return sorted(set(out))

    def data_refs(self, target):
        """RVAs in .rdata/.data holding `target` as a 64-bit pointer (vtable slots, tables)."""
        want = np.uint64(self.base + target)
        out = []
        for s in self.pe.sections:
            name = s.Name.rstrip(b"\0").decode()
            if name not in (".rdata", ".data"):
                continue
            lo = s.VirtualAddress
            n = s.Misc_VirtualSize // 8
            q = np.frombuffer(self.img, dtype="<u8", count=n, offset=lo)
            out += [lo + 8 * int(i) for i in np.nonzero(q == want)[0]]
        return out

    def function_of(self, rva):
        i = bisect.bisect_right(self.fn_begin, rva) - 1
        if i >= 0 and self.fn_begin[i] <= rva < self.fn_end[i]:
            return self.fn_begin[i], self.fn_end[i]
        return None

    def whole_function(self, rva):
        """(begin, end) of the function at rva, following .pdata chunks that are contiguous (a function the compiler
        split has several unwind entries; the entry's own chunk is what is printed)."""
        f = self.function_of(rva)
        if not f:
            return (rva, rva + 0x40)
        begin, end = f
        # the compiler gives one function several unwind entries, back to back: follow them while the next one starts
        # exactly where this one ends and is not after padding
        while True:
            i = bisect.bisect_left(self.fn_begin, end)
            if i < len(self.fn_begin) and self.fn_begin[i] == end and self.img[end - 1] != 0xCC and self.img[end - 1] != 0xC3:
                end = self.fn_end[i]
            else:
                return begin, end

    # ---- what an address is ----
    def vtable_name(self, rva):
        """The class whose vtable starts at this rva, or ''."""
        if not (self.rdata[0] <= rva - 8 < self.rdata[1]):
            return ""
        col = self.u64(rva - 8) - self.base
        if not (0 < col < len(self.img) - 0x20) or self.u32(col) != 1 or self.u32(col + 0x14) != col:
            return ""
        td = self.u32(col + 0x0C)
        return self.cstr(td + 0x10) if 0 < td < len(self.img) - 0x20 else ""

    def describe(self, rva):
        if rva in self.names:
            return self.names[rva]
        if self.text[0] <= rva < self.text[1]:
            f = self.function_of(rva)
            if f and f[0] in self.names:
                return f"{self.names[f[0]]}+{rva - f[0]:#x}"
            return ""
        if 0 < rva < len(self.img) - 8:
            v = self.vtable_name(rva)
            if v:
                return "vtable of " + v
            raw = self.img[rva:rva + 120]
            end = raw.find(b"\0")
            if end >= 4 and all(32 <= c < 127 or c in (9, 10) for c in raw[:end]):
                return '"' + raw[:end].decode().replace("\n", "\\n") + '"'
            if raw[:3] == b".?A":
                return "type " + self.cstr(rva)
        return ""

    def listing(self, rva, limit=0):
        begin, end = self.whole_function(rva)
        lines = [f"=== function {begin:#x}..{end:#x} ({end - begin:#x} bytes)  {self.names.get(begin, '')}"]
        count = 0
        for ins in self.md.disasm(bytes(self.img[begin:end]), begin):
            note = ""
            m = re.search(r"\[rip ([+-]) (0x[0-9a-f]+)\]", ins.op_str)
            target = None
            if m:
                target = ins.address + ins.size + (int(m.group(2), 16) if m.group(1) == "+" else -int(m.group(2), 16))
            elif ins.mnemonic in ("call", "jmp") or ins.mnemonic.startswith("j"):
                if ins.op_str.startswith("0x"):
                    target = int(ins.op_str, 16)
            if target is not None:
                d = self.describe(target)
                if ins.mnemonic == "call" or (ins.mnemonic == "jmp" and not (begin <= target < end)):
                    note = f"    ; {target:#x} {d}"
                elif d:
                    note = f"    ; {d}"
                elif m:
                    note = f"    ; data {target:#x}"
            lines.append(f"  {ins.address:8x}  {ins.mnemonic:8s}{ins.op_str}{note}")
            count += 1
            if limit and count >= limit:
                lines.append(f"  ... cut at {limit} instructions; the function goes on to {end:#x}")
                break
        return lines


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("str"); s.add_argument("text"); s.add_argument("--exact", action="store_true")
    s = sub.add_parser("ref"); s.add_argument("rva")
    s = sub.add_parser("fn"); s.add_argument("rva"); s.add_argument("-n", type=int, default=0)
    s = sub.add_parser("vt"); s.add_argument("cls"); s.add_argument("slot", nargs="?", type=int)
    s = sub.add_parser("bytes"); s.add_argument("pattern", help='a regular expression over the code bytes, written as hex: "66 83 8. d0 00 00 00 01"')
    s = sub.add_parser("name"); s.add_argument("rva"); s.add_argument("name"); s.add_argument("how", nargs="?", default="")
    a = ap.parse_args()
    f = Finder()

    def show_refs(target):
        found = f.refs(target)
        for site, kind in found:
            fn = f.function_of(site)
            where = f"in function {fn[0]:#x} {f.names.get(fn[0], '')}" if fn else "outside any function"
            print(f"    {kind:8s} at {site - 1:#x}  {where}")
        for d in f.data_refs(target):
            # which vtable is this slot in?
            owner = ""
            for back in range(0, 400):
                v = f.vtable_name(d - 8 * back)
                if v:
                    owner = f"slot {back} of the vtable of {v}"
                    break
            print(f"    pointer  at {d:#x}  {owner}")
        if not found:
            print("    (no code refers to it by a relative address)")

    if a.cmd == "str":
        needle = a.text.encode()
        at, hits = 0, []
        while True:
            at = f.img.find(needle, at)
            if at < 0:
                break
            start = at
            if not a.exact:
                while start > 0 and 32 <= f.img[start - 1] < 127:
                    start -= 1
            elif f.img[at - 1] != 0 or f.img[at + len(needle)] != 0:
                at += 1
                continue
            hits.append(start)
            at += 1
        for h in sorted(set(hits))[:40]:
            print(f"{h:#x}  {f.describe(h) or f.cstr(h)[:100]}")
            show_refs(h)
        if not hits:
            print("not in the exe")
    elif a.cmd == "ref":
        show_refs(int(a.rva, 16))
    elif a.cmd == "fn":
        print("\n".join(f.listing(int(a.rva, 16), a.n)))
    elif a.cmd == "vt":
        tables = f.vtables(a.cls)
        if not tables:
            sys.exit(f"no class {a.cls} in the exe's RTTI")
        vt = tables[0][0]
        slots = f.slots(vt)
        print(f"vtable of {a.cls} at {vt:#x}, {len(slots)} slots")
        for i, rva in enumerate(slots):
            if a.slot is None or a.slot == i:
                print(f"  {i:3d}  +{8 * i:#05x}  {rva:#x}  {f.size(rva):#6x}  {f.names.get(rva, '')}")
    elif a.cmd == "bytes":
        # each token is a byte in hex, with "." for any nibble: turned into a bytes regex
        parts = []
        for tok in a.pattern.split():
            if "." not in tok:
                parts.append(re.escape(bytes([int(tok, 16)])))
            else:
                parts.append(b"[" + b"".join(re.escape(bytes([v])) for v in range(256) if re.fullmatch(tok, f"{v:02x}")) + b"]")
        lo, hi = f.text
        hits = [lo + m.start() for m in re.finditer(b"".join(parts), bytes(f.img[lo:hi]), re.S)]
        for h in hits[:60]:
            fn = f.function_of(h)
            print(f"  {h:#x}  " + (f"in function {fn[0]:#x} ({fn[1] - fn[0]:#x} bytes) {f.names.get(fn[0], '')}" if fn else "outside any function"))
        print(f"{len(hits)} place(s)")
    elif a.cmd == "name":
        with open(NAMES, "a") as out:
            out.write(f"{int(a.rva, 16):#x}\t{a.name}\t{a.how}\n")
        print(f"named {int(a.rva, 16):#x} {a.name}")


if __name__ == "__main__":
    main()
