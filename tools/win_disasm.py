#!/usr/bin/env python3
"""Disassemble vtable methods of the widget classes in the WINDOWS ck3.exe to recover member offsets.

  uv run tools/win_disasm.py getters           # list trivial member-getter offsets per class
  uv run tools/win_disasm.py dump 0x37509E0    # full disassembly of one function RVA
  uv run tools/win_disasm.py members 0x37509E0 # this-relative offsets a function touches

The exe comes from CK3ACCESS_WIN_EXE, else the Steam path on Windows. From the exploratory phase (2026-06): the
VTABLES below are that build's RVAs and are STALE for any later build (regenerate with win_rtti_dump.py). The Mac
counterpart is disasm.py.

Trivial getters ("lea/mov rax,[rcx+disp]; ret") directly reveal a member offset,
since rcx is the `this` pointer in MSVC x64. This turns the live-memory guessing
into exact, static offsets.
"""
import os, sys, struct, pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64, x86_const

EXE = os.environ.get("CK3ACCESS_WIN_EXE") or r"C:\Program Files (x86)\Steam\steamapps\common\Crusader Kings III\binaries\ck3.exe"
pe = pefile.PE(EXE, fast_load=True)
img = pe.get_memory_mapped_image()
base = pe.OPTIONAL_HEADER.ImageBase
md = Cs(CS_ARCH_X86, CS_MODE_64)
md.detail = True
MEMBER_REGS = {"rcx", "rbx", "rsi", "rdi", "rbp", "r12", "r13", "r14", "r15"}

def sect(name):
    for s in pe.sections:
        if s.Name.rstrip(b"\x00").decode(errors="ignore") == name:
            return s.VirtualAddress, s.VirtualAddress + s.Misc_VirtualSize
TEXT = sect(".text")
def in_text(va): return base+TEXT[0] <= va < base+TEXT[1]

# Widget vtables (RVA) from rtti_dump.py output.
VTABLES = {
    "CPdxGuiWidget":     0x4504EA0,
    "CPdxGuiTextWidget": 0x450E7C0,
    "CPdxGuiTextbox":    0x451BC90,
    "CPdxGuiContainer":  0x45177A0,
    "CPdxGuiTree":       0x4515BA8,
}

def vmethods(vt_rva, limit=64):
    out = []
    for i in range(limit):
        val = struct.unpack_from("<Q", img, vt_rva + i*8)[0]
        if not in_text(val): break
        out.append(val - base)
    return out

def insns(rva, maxn=24):
    code = img[rva:rva+maxn*15]
    return list(md.disasm(code, base+rva))[:maxn]

def trivial_getter(rva):
    """If method is (optional mov rax,rcx) lea/mov rax,[rcx+disp]; ret -> return disp."""
    ins = insns(rva, 6)
    if not ins: return None
    i = 0
    if ins[0].mnemonic == "mov" and ins[0].op_str == "rax, rcx":
        i = 1
    if i >= len(ins): return None
    m = ins[i]
    if m.mnemonic in ("lea", "mov") and m.op_str.startswith("rax, [rcx"):
        # parse [rcx + 0x...]
        s = m.op_str
        if "+ 0x" in s:
            disp = int(s.split("+ 0x")[1].split("]")[0], 16)
        elif "[rcx]" in s:
            disp = 0
        else:
            return None
        if i+1 < len(ins) and ins[i+1].mnemonic == "ret":
            return (m.mnemonic, disp)
    return None

if sys.argv[1] == "getters":
    for cls, vt in VTABLES.items():
        ms = vmethods(vt)
        print(f"== {cls}  vtable RVA 0x{vt:X}  ({len(ms)} vmethods) ==")
        for idx, m in enumerate(ms):
            g = trivial_getter(m)
            if g:
                print(f"  v[{idx:2}] RVA 0x{m:X}  {g[0]} rax,[this+0x{g[1]:X}]")
        print()
elif sys.argv[1] == "dump":
    rva = int(sys.argv[2], 16)
    for ins in insns(rva, 60):
        print(f"  0x{ins.address-base:X}  {ins.mnemonic:7} {ins.op_str}")
        if ins.mnemonic == "ret" or ins.mnemonic == "int3":
            break
elif sys.argv[1] == "members":
    # Collect this-relative member offsets accessed by a function, to map struct
    # layout. Reports each [reg+disp] displacement seen, with counts.
    rva = int(sys.argv[2], 16)
    code = img[rva:rva + 400*15]
    counts = {}
    n = 0
    for ins in md.disasm(code, base + rva):
        n += 1
        if ins.mnemonic == "int3" or n > 400:
            break
        for op in ins.operands:
            if op.type == x86_const.X86_OP_MEM and op.mem.base != 0:
                reg = ins.reg_name(op.mem.base)
                d = op.mem.disp
                if reg in MEMBER_REGS and 0x10 <= d <= 0x3000:
                    counts[d] = counts.get(d, 0) + 1
    print(f"member offsets accessed in 0x{rva:X} (disp: count):")
    for d in sorted(counts):
        print(f"  +0x{d:X}: {counts[d]}")
