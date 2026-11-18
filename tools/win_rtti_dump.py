#!/usr/bin/env python3
"""Static RTTI extractor for the WINDOWS ck3.exe (the Windows build has no symbols; RTTI is what names its classes).

  uv run tools/win_rtti_dump.py <path to ck3.exe>      (or set CK3ACCESS_WIN_EXE; default: the Steam path on Windows)

Writes build/windows/rtti-map.txt. From the exploratory phase (2026-06), paths made relocatable 2026-11-18 and not
rerun since: the Mac counterparts are sym.py and vtable.py.

Walks MSVC x64 RTTI to recover, for every class with RTTI:
  - the mangled class name
  - its vtable RVA(s)
  - its base classes (inheritance chain)
  - the virtual method RVAs in each vtable

No live game and no disassembler needed. Output: a full text map plus a printed
summary for the GUI classes we care about. Offsets are static (anchored later at
runtime against the live module base, which moves under ASLR).
"""
import os, sys, struct, pefile

EXE = (sys.argv[1] if len(sys.argv) > 1 else None) or os.environ.get("CK3ACCESS_WIN_EXE") or \
    r"C:\Program Files (x86)\Steam\steamapps\common\Crusader Kings III\binaries\ck3.exe"
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "windows", "rtti-map.txt")
os.makedirs(os.path.dirname(OUT), exist_ok=True)
TARGETS = ["CPdxGuiTextbox", "CPdxGuiGfxTypeTextbox", "CPdxGuiTextWidget",
           "CPdxGuiWidget", "CPdxGuiTree", "CInterfaceApplication",
           "CPdxGuiContainer", "CPdxGuiButton"]

pe = pefile.PE(EXE, fast_load=True)
img = pe.get_memory_mapped_image()
base = pe.OPTIONAL_HEADER.ImageBase
N = len(img)

def u32(rva): return struct.unpack_from("<I", img, rva)[0] if 0 <= rva <= N-4 else 0
def u64(rva): return struct.unpack_from("<Q", img, rva)[0] if 0 <= rva <= N-8 else 0

def sect(name):
    for s in pe.sections:
        if s.Name.rstrip(b"\x00").decode(errors="ignore") == name:
            return s.VirtualAddress, s.VirtualAddress + s.Misc_VirtualSize
    return None
text = sect(".text"); rdata = sect(".rdata"); data = sect(".data")
def in_text(va): return text and base+text[0] <= va < base+text[1]

def cstr(rva, maxlen=512):
    end = img.find(b"\x00", rva, rva+maxlen)
    return img[rva:end].decode("ascii", "ignore") if end > rva else ""

# 1) Find Complete Object Locators in .rdata: x64 signature==1 and pSelf==own RVA.
cols = {}  # col_rva -> dict(name, td_rva, chd_rva)
for rva in range(rdata[0], rdata[1]-0x18, 4):
    if u32(rva) != 1:            # signature
        continue
    if u32(rva+0x14) != rva:     # pSelf must equal this COL's own RVA (x64)
        continue
    td = u32(rva+0x0C)
    name = cstr(td+0x10)
    if not name.startswith(".?A"):
        continue
    cols[rva] = dict(name=name, td=td, chd=u32(rva+0x10))

# 2) Map COL VA -> rva, then one pass over .rdata for the vtable back-pointer
#    ([vtable-8] points at the COL; vtable starts at that slot + 8).
col_va = {base+rva: rva for rva in cols}
vtables = {}  # name -> list of vtable_rva
for rva in range(rdata[0], rdata[1]-8, 8):
    v = u64(rva)
    if v in col_va:
        nm = cols[col_va[v]]["name"]
        vtables.setdefault(nm, []).append(rva + 8)

def vmethods(vt_rva, limit=64):
    out = []
    for i in range(limit):
        val = u64(vt_rva + i*8)
        if not in_text(val):
            break
        out.append(val - base)
    return out

def bases(chd_rva):
    if not chd_rva: return []
    num = u32(chd_rva+0x08)
    arr = u32(chd_rva+0x0C)
    res = []
    for i in range(min(num, 32)):
        bcd = u32(arr + i*4)
        td = u32(bcd)             # BaseClassDescriptor.pTypeDescriptor
        nm = cstr(td+0x10)
        if nm.startswith(".?A"):
            res.append(nm)
    return res

# demangle the simple ".?AV<Name>@@" / namespaced forms to a readable head
def short(n):
    s = n[4:] if n[:4] in (".?AV", ".?AU") else n
    return s.rstrip("@")

# 3) Write the full map and print targets.
name_to_chd = {c["name"]: c["chd"] for c in cols.values()}
with open(OUT, "w", encoding="utf-8") as f:
    f.write(f"ck3.exe RTTI map  imagebase=0x{base:X}  classes={len(vtables)}\n\n")
    for nm in sorted(vtables):
        vts = vtables[nm]
        f.write(f"{short(nm)}\n")
        for vt in vts:
            f.write(f"    vtable RVA 0x{vt:X}  methods={len(vmethods(vt))}\n")
        bs = bases(name_to_chd.get(nm, 0))
        if len(bs) > 1:
            f.write("    bases: " + " <- ".join(short(b) for b in bs[1:]) + "\n")
print(f"wrote {OUT}  ({len(vtables)} classes with vtables, {len(cols)} COLs)\n")

for t in TARGETS:
    key = next((n for n in vtables if short(n) == t), None)
    if not key:
        print(f"== {t}: NOT FOUND ==")
        continue
    print(f"== {t} ==")
    for vt in vtables[key]:
        ms = vmethods(vt)
        print(f"  vtable RVA 0x{vt:X}  ({len(ms)} vmethods)")
        print("   vmethod RVAs:", " ".join(f"0x{m:X}" for m in ms[:16]))
    bs = bases(name_to_chd.get(key, 0))
    if len(bs) > 1:
        print("  bases:", " <- ".join(short(b) for b in bs[1:]))
    print()
