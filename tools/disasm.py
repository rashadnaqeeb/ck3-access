"""Disassemble one of the game's functions by its real name, straight from the binary on disk, with every call,
branch and data reference annotated with the symbol it lands on (or the string literal, or the imported function).

  uv run tools/disasm.py 'CPdxGuiTextWidget::GetText() const'      the name must match exactly one function:
  uv run tools/disasm.py CPdxGuiWidget::AccessParent                a substring is enough when it is unique,
  uv run tools/disasm.py 0x106a0e1ac                                or give the address (overloads, folded bodies)
  uv run tools/disasm.py NAME --past 40                             40 more instructions after the function's end

ALWAYS THE WHOLE FUNCTION, and nothing after it: read all of it before calling it or taking an offset from it
(.claude/rules/binding.md, "Read the whole function"). The header's `entry:` line says what the function reads before it writes
anything, on any path up to its first calls and followed through tail calls: which argument registers it takes
(x0 is `this` for a member function; a static one starts at its first parameter) and whether it reads x8, which
means it RETURNS AN OBJECT THROUGH THE CALLER'S BUFFER and must be called through a function type that returns a
struct. What its callees read of registers it passes through untouched is not in that line; the body is the truth.

`tools/disasm_all.py` writes every function this way into build/disasm/ once, for grep and for reading without
waiting; `disasm.py --where NAME` says which file and line a function is in there.

Needs `sym.py dump` first. arm64 by default; --arch x86_64 reads the Intel slice. Offsets you read off a
`[x0, #0x..]` operand are this-relative member offsets in the MAC build's layout (libc++, Itanium ABI): they are
not the Windows offsets (see docs/platforms.md)."""
import argparse, bisect, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import capstone
import gamepath, macho, sym


class Table:
    """address -> the best name there. Identical function bodies are folded by the linker, so one address can carry
    many names: keep the shortest that is not a .cold fragment and count the rest."""

    def __init__(self, arch):
        self.best, self.count, self.size, self.kind = {}, {}, {}, {}
        for addr, t, size, name in sym.rows(arch):
            self.count[addr] = self.count.get(addr, 0) + 1
            old = self.best.get(addr)
            if old is None or (sym.COLD.search(old) and not sym.COLD.search(name)) or \
                    (len(name) < len(old) and not sym.COLD.search(name)):
                self.best[addr], self.size[addr], self.kind[addr] = name, size, t
        self.addrs = sorted(self.best)

    def at(self, addr):
        """'name', 'name+0x10' or '' for an address; folded aliases shown as a count."""
        i = bisect.bisect_right(self.addrs, addr) - 1
        if i < 0:
            return ""
        a = self.addrs[i]
        off = addr - a
        if off and off >= max(self.size[a], 1):
            return ""
        extra = f" (+{self.count[a] - 1} folded)" if self.count[a] > 1 else ""
        return self.best[a] + (f"+{off:#x}" if off else "") + extra


def resolve(needle, arch):
    if needle.lower().startswith("0x"):
        return int(needle, 16), None
    hits = [(a, s, n) for a, t, s, n in sym.rows(arch) if t in "tT" and needle in n and (".cold" in needle or not sym.COLD.search(n))]
    # the tightest reading that matches anything wins: the whole name, then the name before its parameter list,
    # then a prefix, then anywhere (which also finds the templates that merely mention the function)
    for tighter in (lambda n: n == needle, lambda n: n.startswith(needle + "("), lambda n: n.startswith(needle)):
        narrowed = [h for h in hits if tighter(h[2])]
        if narrowed:
            hits = narrowed
            break
    # a constructor or destructor has two bodies of one name (the complete one a 4-byte jump to the base one): the
    # body with the code is meant
    if len({a for a, _, _ in hits}) > 1 and len({n for _, _, n in hits}) == 1:
        hits = [max(hits, key=lambda h: h[1])]
    if len({a for a, _, _ in hits}) != 1:
        print(f"{len(hits)} functions match {needle!r}; give more of the name (parameters disambiguate) or an address:")
        for a, s, n in hits[:30]:
            print(f"  {a:#x}  {s:6x}  {n[:200]}")
        sys.exit(1)
    return hits[0][0], hits[0][2]


def describe(addr, mo, table, stubs):
    if addr in stubs:
        return "import " + stubs[addr]
    sec = mo.section_at(addr)
    if sec is None:
        return ""
    if sec.name == "__cstring":
        s = mo.cstring(addr)
        return "" if s is None else '"' + s.replace("\n", "\\n")[:120] + '"'
    if sec.name == "__got":
        kind, target = mo.pointer(addr)
        return f"got -> {target if kind == 'bind' else table.at(target)}"
    return table.at(addr)


ARGS = ["x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7"]


def canonical(name):
    """w3 -> x3, d1 / s1 / q1 -> v1: the register an argument travels in, whatever width it is read at."""
    if len(name) >= 2 and name[1:].isdigit():
        if name[0] in "wx":
            return "x" + name[1:]
        if name[0] in "bhsdqv":
            return "v" + name[1:]
    return name


class Disassembler:
    def __init__(self, arch="arm64"):
        self.arch = arch
        self.arm = arch == "arm64"
        self.mo = macho.MachO(gamepath.BINARY, arch)
        self.table = Table(arch)
        self.stubs = self.mo.stubs()
        self.md = capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM) if self.arm else \
            capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        self.md.detail = True

    def size_of(self, start):
        return self.table.size.get(start) or 0

    def lines(self, start, size):
        """The function at `start` as text lines, one per instruction."""
        mo, table, stubs, arm = self.mo, self.table, self.stubs, self.arm
        out = []
        pages = {}                                  # register -> page address from the last adrp (arm64)
        for ins in self.md.disasm(mo.read(start, size), start):
            note = ""
            ops = ins.operands
            if arm:
                if ins.mnemonic == "adrp":
                    pages[ops[0].reg] = ops[1].imm
                elif ins.mnemonic == "adr":
                    note = describe(ops[1].imm, mo, table, stubs)
                elif ins.mnemonic == "add" and len(ops) == 3 and ops[1].type == capstone.arm64.ARM64_OP_REG and \
                        ops[1].reg in pages and ops[2].type == capstone.arm64.ARM64_OP_IMM:
                    note = describe(pages[ops[1].reg] + ops[2].imm, mo, table, stubs)
                elif ins.mnemonic.startswith("ldr") or ins.mnemonic.startswith("str"):
                    mem = next((o for o in ops if o.type == capstone.arm64.ARM64_OP_MEM), None)
                    if mem is not None and mem.mem.base in pages and not mem.mem.index:
                        note = describe(pages[mem.mem.base] + mem.mem.disp, mo, table, stubs)
                elif ops and ops[-1].type == capstone.arm64.ARM64_OP_IMM and \
                        (ins.mnemonic in ("b", "bl", "cbz", "cbnz", "tbz", "tbnz") or ins.mnemonic.startswith("b.")):
                    target = ops[-1].imm
                    if not (start <= target < start + size):
                        note = describe(target, mo, table, stubs)
                if ins.mnemonic in ("bl", "blr"):   # calls clobber the caller-saved registers
                    pages.clear()
                elif ins.mnemonic != "adrp" and pages:   # a register written by anything else no longer holds a page
                    try:
                        for r in ins.regs_access()[1]:
                            pages.pop(r, None)
                    except capstone.CsError:
                        pass
            else:
                for o in ops:
                    if o.type == capstone.x86.X86_OP_IMM and ins.mnemonic in ("call", "jmp") or \
                            (ins.mnemonic.startswith("j") and o.type == capstone.x86.X86_OP_IMM):
                        if not (start <= o.imm < start + size):
                            note = describe(o.imm, mo, table, stubs)
                    elif o.type == capstone.x86.X86_OP_MEM and o.mem.base == capstone.x86.X86_REG_RIP:
                        note = describe(ins.address + ins.size + o.mem.disp, mo, table, stubs)
            out.append(f"  {ins.address:x}  {ins.mnemonic:8}{ins.op_str}" + (f"    ; {note}" if note else ""))
        return out

    def access(self, ins):
        """The argument registers an instruction reads and writes."""
        try:
            r, w = ins.regs_access()
        except capstone.CsError:
            return set(), set()
        reads = {canonical(ins.reg_name(x)) for x in r}
        writes = {canonical(ins.reg_name(x)) for x in w}
        if ins.mnemonic in ("cmp", "cmn", "tst"):
            # capstone reports the register a compare READS as written (the alias hides the discarded result)
            regs = {canonical(ins.reg_name(o.reg)) for o in ins.operands if o.type == capstone.arm64.ARM64_OP_REG}
            reads |= regs
            writes -= regs
        return reads, writes

    def entry(self, start):
        """How the function must be called, read from its code: the argument registers that some path reads before
        writing them, x8 among them or not. Every path is followed from the entry until it calls something or
        returns; a tail call is followed into the function it jumps to. What a callee reads of the registers this
        function passes through untouched is not seen: the line names the first callees for that. arm64 only."""
        if not self.arm:
            return ""
        read, trail, callees, endings = set(), [], [], set()
        jobs = [(start, frozenset(), 0)]
        seen_functions = set()
        while jobs:
            entry_addr, entry_written, depth = jobs.pop()
            if (entry_addr, entry_written) in seen_functions or depth > 3:
                continue
            seen_functions.add((entry_addr, entry_written))
            size = self.size_of(entry_addr) or 0x100
            code = {ins.address: ins for ins in self.md.disasm(self.mo.read(entry_addr, min(size, 0x4000)), entry_addr)}
            state = {}                                  # address -> registers written on every path that reaches it
            work = [(entry_addr, entry_written)]
            while work:
                addr, written = work.pop()
                while addr in code:
                    old = state.get(addr)
                    if old is not None:
                        merged = old & written
                        if merged == old:
                            break                       # nothing new arrives here
                        written = merged
                    state[addr] = written
                    ins = code[addr]
                    reads, writes = self.access(ins)
                    read |= {r for r in reads if r in ARGS and r not in written}
                    m = ins.mnemonic
                    if m in ("bl", "blr"):
                        name = describe(ins.operands[0].imm, self.mo, self.table, self.stubs) if m == "bl" else "a pointer"
                        if name and name not in callees:
                            callees.append(name)
                        break
                    if m == "ret":
                        endings.add("returns")
                        break
                    if m == "br":
                        endings.add("jumps through a pointer")
                        break
                    written = written | frozenset(writes)
                    target = ins.operands[-1].imm if ins.operands and ins.operands[-1].type == capstone.arm64.ARM64_OP_IMM else None
                    if m == "b":
                        if entry_addr <= target < entry_addr + size:
                            addr = target
                            continue
                        name = self.table.at(target) or hex(target)
                        if name not in trail:
                            trail.append(name)
                        jobs.append((target, written, depth + 1))
                        break
                    if m.startswith("b.") or m in ("cbz", "cbnz", "tbz", "tbnz"):
                        if target is not None and entry_addr <= target < entry_addr + size:
                            work.append((target, written))
                    addr += ins.size
        ints = sorted((r for r in read if r[0] == "x" and r != "x8"), key=lambda r: int(r[1:]))
        floats = sorted((r for r in read if r[0] == "v"), key=lambda r: int(r[1:]))
        parts = ["reads " + (" ".join(ints + floats) or "no argument register")]
        if "x8" in read:
            parts.append("READS x8: returns an object through the caller's buffer (call it as returning a struct)")
        if trail:
            parts.append("tail-calls " + ", ".join(trail[:3]))
        if callees:
            parts.append("first calls " + ", ".join(c[:90] for c in callees[:3]) + (" ..." if len(callees) > 3 else "")
                         + " (they may read registers passed through)")
        return "; ".join(parts)

    def function(self, start, name=None, past=0):
        """Header and body of one function, as text lines."""
        size = self.size_of(start)
        known = bool(size)
        if not known:
            size = 0x100
        out = [f"=== {start:#x}  {size:#x} bytes{'' if known else ' (size unknown: 0x100 shown)'}  {self.table.at(start) or name or ''}"]
        e = self.entry(start)
        if e:
            out.append(f"    entry: {e}")
        out += self.lines(start, size)
        out.append(f"=== end of function, {size // 4 if self.arm else '?'} instructions")
        if past:
            out += self.lines(start + size, past * 4)
        return out


def where(needle, arch):
    """Which file of the full dump (tools/disasm_all.py) holds a function, and at which line."""
    index = os.path.join(sym.ROOT, "build", "disasm", arch, "index.tsv")
    if not os.path.isfile(index):
        sys.exit("no dump yet: run `uv run tools/disasm_all.py` once (a few minutes)")
    n = 0
    with open(index) as f:
        for line in f:
            if needle in line:
                addr, size, path, lineno, name = line.rstrip("\n").split("\t", 4)
                print(f"build/disasm/{arch}/{path}:{lineno}  {addr}  {size} bytes  {name[:160]}")
                n += 1
                if n >= 40:
                    print("... more; give more of the name")
                    break
    if not n:
        print("not in the dump")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("name")
    ap.add_argument("--past", type=int, default=0, help="also print this many instructions after the function's end")
    ap.add_argument("--where", action="store_true", help="find the function in the full dump instead")
    ap.add_argument("--arch", default="arm64", choices=sorted(macho.CPU))
    a = ap.parse_args()
    if a.where:
        return where(a.name, a.arch)
    start, name = resolve(a.name, a.arch)
    print("\n".join(Disassembler(a.arch).function(start, name, a.past)))


if __name__ == "__main__":
    main()
