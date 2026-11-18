"""Disassemble one of the game's functions by its real name, straight from the binary on disk, with every call,
branch and data reference annotated with the symbol it lands on (or the string literal, or the imported function).

  uv run tools/disasm.py 'CPdxGuiTextWidget::GetText() const'      the name must match exactly one function:
  uv run tools/disasm.py CPdxGuiWidget::AccessParent                a substring is enough when it is unique,
  uv run tools/disasm.py 0x106a0e1ac                                or give the address (overloads, folded bodies)
  uv run tools/disasm.py NAME 400                                   optional instruction limit (default: whole function)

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


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("name")
    ap.add_argument("count", nargs="?", type=int, default=0)
    ap.add_argument("--arch", default="arm64", choices=sorted(macho.CPU))
    a = ap.parse_args()
    mo = macho.MachO(gamepath.BINARY, a.arch)
    start, name = resolve(a.name, a.arch)
    table = Table(a.arch)
    stubs = mo.stubs()
    size = table.size.get(start) or 0x400
    if a.count:
        size = max(size, a.count * (4 if a.arch == "arm64" else 15))
    code = mo.read(start, size)
    print(f"=== {start:#x}  {size:#x} bytes  {table.at(start) or name or ''}")
    arm = a.arch == "arm64"
    md = capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM) if arm else capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    md.detail = True
    pages = {}                                  # register -> page address from the last adrp (arm64)
    for n, ins in enumerate(md.disasm(code, start)):
        if a.count and n >= a.count:
            break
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
            if ins.mnemonic != "adrp":         # a register written by anything else no longer holds a page
                try:
                    for r in ins.regs_access()[1]:
                        pages.pop(r, None)
                except capstone.CsError:
                    pass
            if ins.mnemonic in ("bl", "blr"):   # calls clobber the caller-saved registers
                pages.clear()
        else:
            for o in ops:
                if o.type == capstone.x86.X86_OP_IMM and ins.mnemonic in ("call", "jmp") or \
                        (ins.mnemonic.startswith("j") and o.type == capstone.x86.X86_OP_IMM):
                    if not (start <= o.imm < start + size):
                        note = describe(o.imm, mo, table, stubs)
                elif o.type == capstone.x86.X86_OP_MEM and o.mem.base == capstone.x86.X86_REG_RIP:
                    note = describe(ins.address + ins.size + o.mem.disp, mo, table, stubs)
        print(f"  {ins.address:x}  {ins.mnemonic:8}{ins.op_str}" + (f"    ; {note}" if note else ""))


if __name__ == "__main__":
    main()
