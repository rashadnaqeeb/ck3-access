"""The rows of the Windows binding (src/win/game_binding.cpp) against a Windows ck3.exe: the Windows counterpart of
tools/layout_check.py, and the way to carry the rows to the next build of the game.

  uv run tools/win_rows.py [check] [--exe PATH]
      Every row against the exe it was read from (build/windows/ck3.exe, or CK3ACCESS_WIN_EXE):
        - the exe is the build the rows are for (the two numbers bind() compares);
        - an `at_rva(...)` address is the first instruction of a function, or the vtable of the class it names;
        - a `// data:` address is in a data section and the function given for it (`@0x...`) refers to it;
        - a member offset appears in the code of the function its comment gives with `@0x...`.
      Numbers with no function address beside them, and numbers that are not offsets in code (flag bits, a vtable
      slot, enum values) are listed as NOT CHECKED. Passing is necessary, not sufficient.

  uv run tools/win_rows.py port NEW_EXE [--exe OLD_EXE] [--write]
      Where everything the rows name is in ANOTHER build's exe. A function is found by its own bytes, with every
      address inside them left out (calls, jumps, references to data move with each build; the rest of a function
      that did not change does not). A function found exactly once is "same"; one found several times is settled
      by its place among its neighbours ("by place"); one not found has CHANGED and must be read again by hand
      (tools/win_find.py), as must every offset taken from it. A global's new address is read from the same
      instruction of the function that refers to it. The vtable is found by its class name. Prints old and new
      side by side. With --write, when everything was found and no offset wants reading again, the source file is
      rewritten for the new build (every address, and the two numbers bind() knows the build by), and the names
      recorded for the old exe (names.tsv beside it) are carried to a names.tsv beside the new one. The rows are
      then for the new build ONLY; the old numbers are in git. It also files the folders: the old exe's goes to
      build/windows-<its Steam build>/ and the new one's becomes build/windows/ (moved, never deleted). The new
      exe comes out of the VM with `vmps tools/win/copy_exe.ps1`. Nothing here is proof: the regression walk is.
      With --write --partial it writes all the same when something was not found: every address that was found is
      carried, the rest stay as they were (the old build's, wrong for the new one), and `win_rows.py check` against
      the new exe then fails on exactly those: find them by hand (tools/win_find.py) and fix those rows.

The format it reads, in src/win/game_binding.cpp:
  at_rva(gui.on_click, 0x406e1b0);              // CPdxGuiButtonBase::OnClick   [how it was found]
  constexpr uintptr_t kGuiContext = 0x6a640e8;  // data: what it is   [the function that loads it @0x40b7850]
  at.widget_name = 0x1b8;                       // [CPdxGuiWidget::GetWidgetInfo @0x4049660: "Name: %s"]
  at.context_data_tick = 0x464;                 // [the same]            (the functions of the row above)
"""
import argparse, bisect, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import capstone
import numpy as np
from win_vtable import WinExe, EXE

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(ROOT, "src", "win", "game_binding.cpp")


def read_rows():
    """The rows of the source file: functions, data globals, the vtable, member offsets, and the build's two numbers."""
    functions, data, offsets, build, vtables = [], [], [], None, []
    previous = []
    for number, line in enumerate(open(SOURCE), 1):
        code, _, comment = line.partition("//")
        at = [int(x, 16) for x in re.findall(r"@(0x[0-9a-f]+)", comment)]
        m = re.search(r"TimeDateStamp == (0x[0-9A-Fa-f]+) && nt->OptionalHeader\.SizeOfImage == (0x[0-9A-Fa-f]+)", code)
        if m:
            build = (int(m.group(1), 16), int(m.group(2), 16))
        m = re.search(r"at_rva\(([\w:.]+),\s*(0x[0-9a-f]+)\)", code)
        if m:
            cls = re.search(r"the vtable of (\S+)", comment)
            (vtables if cls else functions).append({"line": number, "name": m.group(1), "rva": int(m.group(2), 16),
                                                     "what": cls.group(1) if cls else comment.strip().split("   ")[0]})
            continue
        m = re.search(r"constexpr uintptr_t (\w+) = (0x[0-9a-f]+);", code)
        if m and "data:" in comment:
            data.append({"line": number, "name": m.group(1), "rva": int(m.group(2), 16), "from": at})
            continue
        found = re.findall(r"\b(at\.\w+(?:\[\d\])?|k[A-Z]\w+) = (0x[0-9a-f]+|\d+)[;,]", code)
        if found and "[" in comment:
            if "the same" in comment and not at:
                at = previous
            for name, value in found:
                offsets.append({"line": number, "name": name, "value": int(value, 0), "from": at})
            previous = at
    return functions, data, vtables, offsets, build


class Exe(WinExe):
    def __init__(self, path):
        super().__init__(path)
        self.path = path
        self.md.detail = True
        self.identity = (self.pe.FILE_HEADER.TimeDateStamp, self.pe.OPTIONAL_HEADER.SizeOfImage)

    def extent(self, rva):
        """(begin, end) of the function that STARTS at rva; None when no function starts there. A function with an
        entry in the unwind table: that entry, and the pieces the compiler split off it (back to back, or jumped
        to from inside it at the very next address). A LEAF function has no entry (a setter of two instructions, a
        jump to another function): it must then start on a 16-byte boundary outside every other function, and it
        ends with the return or jump that the padding follows."""
        i = bisect.bisect_left(self.fn_begin, rva)
        if i < len(self.fn_begin) and self.fn_begin[i] == rva:
            end = self.fn_end[i]
            while i + 1 < len(self.fn_begin) and self.fn_begin[i + 1] == end:
                joined = self.img[end - 1] not in (0xCC, 0xC3)
                if not joined:      # or a jump inside the function lands exactly on the next piece
                    joined = any(ins.mnemonic.startswith("j") and ins.op_str == f"{end:#x}" for ins in self.md.disasm(bytes(self.img[rva:end]), rva))
                if not joined:
                    break
                i += 1
                end = self.fn_end[i]
            return rva, end
        if rva % 16 or not (self.text[0] <= rva < self.text[1]) or (i > 0 and rva < self.fn_end[i - 1]):
            return None
        limit = min(rva + 0x200, self.fn_begin[i] if i < len(self.fn_begin) else self.text[1])
        for ins in self.md.disasm(bytes(self.img[rva:limit]), rva):
            after = ins.address + ins.size
            if ins.mnemonic in ("ret", "jmp") and (after >= limit or self.img[after] == 0xCC):
                return rva, after
            if ins.mnemonic == "int3":
                return None
        return None

    def instructions(self, begin, end):
        return list(self.md.disasm(bytes(self.img[begin:end]), begin))

    def signature(self, begin, end):
        """The function's bytes and a mask of the ones that are addresses: a rip-relative displacement; the target of
        a call or a jump that is 4 bytes wide; and a switch's jump table, which the compiler puts after the code
        inside the function and reaches as [image base + index + the table's own address]: that address in the
        instruction, and the table itself. Those move from build to build; nothing else does unless the function's
        own code changed."""
        raw = bytearray(self.img[begin:end])
        fixed = bytearray(b"\x01" * len(raw))
        code_end = end
        for ins in self.instructions(begin, end):
            if ins.address >= code_end:
                break
            off = ins.address - begin
            for o in ins.operands:
                if o.type != capstone.x86.X86_OP_MEM:
                    continue
                if o.mem.base == capstone.x86.X86_REG_RIP and ins.disp_size == 4:
                    for k in range(4): fixed[off + ins.disp_offset + k] = 0
                elif ins.disp_size == 4 and begin <= o.mem.disp < end:      # a table inside the function
                    for k in range(4): fixed[off + ins.disp_offset + k] = 0
                    code_end = min(code_end, o.mem.disp)
            if ins.imm_size == 4 and (ins.mnemonic in ("call", "jmp") or (ins.mnemonic.startswith("j") and ins.size >= 5)):
                for k in range(4): fixed[off + ins.imm_offset + k] = 0
        last = begin
        for ins in self.instructions(begin, code_end):
            last = ins.address + ins.size
        for k in range(min(last, code_end) - begin, len(raw)):     # the tables, and anything capstone would not read
            fixed[k] = 0
        return bytes(raw), bytes(fixed)

    def find(self, raw, fixed):
        """Every place in this exe's code whose bytes agree with `raw` wherever `fixed` says a byte is not an address."""
        # the longest run of fixed bytes is searched for; each hit is then compared whole
        best, run_start, i = (0, 0), None, 0
        for i, f in enumerate(fixed + b"\x00"):
            if f and run_start is None: run_start = i
            if not f and run_start is not None:
                if i - run_start > best[1] - best[0]: best = (run_start, i)
                run_start = None
        anchor = raw[best[0]:best[1]]
        if len(anchor) < 6:
            return None      # too little that is not an address to tell it from anything else
        lo, hi = self.text
        text = bytes(self.img[lo:hi])
        hits, pos = [], text.find(anchor)
        while pos >= 0:
            start = pos - best[0]
            if start >= 0 and start + len(raw) <= len(text) and all(not f or text[start + k] == raw[k] for k, f in enumerate(fixed)):
                hits.append(lo + start)
            pos = text.find(anchor, pos + 1)
        return hits

    def data_references(self, begin, end):
        """[(instruction index, target rva)] of the rip-relative references in a function."""
        out = []
        for i, ins in enumerate(self.instructions(begin, end)):
            for o in ins.operands:
                if o.type == capstone.x86.X86_OP_MEM and o.mem.base == capstone.x86.X86_REG_RIP:
                    out.append((i, ins.address + ins.size + o.mem.disp))
        return out

    def literal(self, rva):
        """The text at an address in read-only data, when it is one (4 printable characters or more); else None."""
        if not (self.rdata[0] <= rva < self.rdata[1]):
            return None
        raw = bytes(self.img[rva:rva + 200])
        end = raw.find(b"\0")
        return raw[:end] if end >= 4 and all(32 <= c < 127 for c in raw[:end]) else None

    def jump_only(self, rva):
        """The target when the function at rva is nothing but one jump to another function; else None."""
        if self.img[rva] != 0xE9 or self.img[rva + 5] != 0xCC:
            return None
        return rva + 5 + int.from_bytes(self.img[rva + 1:rva + 5], "little", signed=True)

    def mentions(self, begin, end, value):
        """Whether a number appears in the function as a displacement or an immediate."""
        for ins in self.instructions(begin, end):
            for o in ins.operands:
                if o.type == capstone.x86.X86_OP_MEM and o.mem.disp == value: return True
                if o.type == capstone.x86.X86_OP_IMM and o.imm == value: return True
        return False

    def referrers(self, target, limit=40):
        """The starts of the functions (those with an unwind entry) whose code refers to an address rip-relatively."""
        lo, hi = self.text
        raw = self.img[lo:hi]
        starts = []
        for shift in range(4):
            n = (len(raw) - shift) // 4
            disp = np.frombuffer(raw, dtype="<i4", count=n, offset=shift).astype(np.int64)
            pos = lo + shift + 4 * np.arange(n, dtype=np.int64)
            for extra in (0, 1, 4):
                for i in np.nonzero(pos + 4 + extra + disp == target)[0]:
                    j = bisect.bisect_right(self.fn_begin, int(pos[i])) - 1
                    if j >= 0 and int(pos[i]) < self.fn_end[j]:
                        starts.append(self.fn_begin[j])
        return sorted(set(starts))[:limit]

    def in_data(self, rva):
        return any(s.VirtualAddress <= rva < s.VirtualAddress + s.Misc_VirtualSize and s.Name.rstrip(b"\0") in (b".data", b".rdata") for s in self.pe.sections)


def check(exe):
    functions, data, vtables, offsets, build = read_rows()
    failed = 0
    def say(ok, text):
        nonlocal failed
        if ok is None: print("NOT CHECKED ", text)
        elif ok: print("ok          ", text)
        else:
            print("FAILED      ", text)
            failed += 1
    say(build == exe.identity, f"the exe is the build the rows are for: rows {build[0]:#x} {build[1]:#x}, exe {exe.identity[0]:#x} {exe.identity[1]:#x}")
    if build != exe.identity:
        print("These rows belong to another build. `win_rows.py port` carries them over; nothing else was checked.")
        return 1
    for f in functions:
        say(exe.extent(f["rva"]) is not None, f"{f['name']} = {f['rva']:#x} starts a function   ({f['what']})")
    for v in vtables:
        tables = [t for t, off in exe.vtables(v["what"]) if off == 0]
        say(v["rva"] in tables, f"{v['name']} = {v['rva']:#x} is the vtable of {v['what']}")
    for d in data:
        if not exe.in_data(d["rva"]):
            say(False, f"{d['name']} = {d['rva']:#x} is not in a data section")
            continue
        if not d["from"]:
            say(None, f"{d['name']} = {d['rva']:#x}: no function address given for it")
            continue
        ext = exe.extent(d["from"][0])
        say(bool(ext) and any(t == d["rva"] for _, t in exe.data_references(*ext)), f"{d['name']} = {d['rva']:#x} is referred to by the function at {d['from'][0]:#x}")
    unchecked = 0
    for o in offsets:
        if not o["from"] or o["value"] < 0x10 or o["name"].startswith(("at.flag_", "at.slot_", "at.tooltip_event_type", "at.focus_reason", "at.unknown_token")):
            unchecked += 1
            say(None, f"{o['name']} = {o['value']:#x}" + ("" if o["from"] else ": no function address given for it"))
            continue
        exts = [exe.extent(r) for r in o["from"]]
        say(all(exts) and any(exe.mentions(*e, o["value"]) for e in exts), f"{o['name']} = {o['value']:#x} appears in the function at " + ", ".join(f"{r:#x}" for r in o["from"]))
    print(f"{len(functions)} functions, {len(vtables)} vtable, {len(data)} globals, {len(offsets) - unchecked} offsets checked; {unchecked} offsets not checkable this way; {failed} FAILED")
    return 1 if failed else 0


def file_folders(old, new):
    """After --write: the folder of the exe the rows WERE for is moved aside under its Steam build's name, and the new
    exe's folder becomes build/windows/, where every tool looks. Nothing is deleted, ever: the old folder holds the
    notes of how each address was found, which exist nowhere else (they were deleted here by hand on 2026-11-19
    and had to be taken back out of a session's transcripts)."""
    current = os.path.dirname(os.path.abspath(EXE))
    old_dir, new_dir = os.path.dirname(os.path.abspath(old.path)), os.path.dirname(os.path.abspath(new.path))
    if new_dir == current:
        return
    if old_dir == current:
        stamp = os.path.join(old_dir, "steam_build.txt")
        name = open(stamp).read().strip() if os.path.isfile(stamp) else f"pe{old.identity[0]:08x}"
        aside = os.path.join(os.path.dirname(current), "windows-" + name)
        if os.path.exists(aside):
            print(f"NOT FILED: {aside} exists already. Move {old_dir} aside by hand (never delete it), then {new_dir} to {current}.")
            return
        os.rename(old_dir, aside)
        print(f"the old build's folder is now {aside}")
    if os.path.exists(current):
        print(f"NOT FILED: {current} is in the way. Move it aside by hand (never delete it), then {new_dir} to {current}.")
        return
    os.rename(new_dir, current)
    print(f"the new build's folder is now {current}")


def port(old, new, write=False, partial=False):
    functions, data, vtables, offsets, build = read_rows()
    if build != old.identity:
        sys.exit(f"the rows are for build {build[0]:#x} {build[1]:#x}, and {old.path} is {old.identity[0]:#x} {old.identity[1]:#x}: give the exe the rows were read from with --exe")
    print(f"from {old.identity[0]:#x} {old.identity[1]:#x} to {new.identity[0]:#x} {new.identity[1]:#x}")
    if old.identity == new.identity:
        sys.exit("the same build: nothing to carry over")
    wanted = {}       # old rva -> what for
    for f in functions: wanted.setdefault(f["rva"], f["name"])
    for d in data:
        for r in d["from"]: wanted.setdefault(r, "refers to " + d["name"])
    for o in offsets:
        for r in o["from"]: wanted.setdefault(r, "gives " + o["name"])
    result = {}       # old rva -> (new rva or None, how)
    candidates = {}
    for rva in sorted(wanted):
        ext = old.extent(rva)
        if not ext:
            result[rva] = (None, "NOT A FUNCTION in the old exe")
            continue
        if old.jump_only(rva) is not None:
            continue         # one jump to another function: found below, through where it jumps
        hits = new.find(*old.signature(*ext))
        if hits and len(hits) > 1:
            # identical but for the addresses in them: told apart by the text those addresses point at
            texts = [(i, old.literal(t)) for i, t in old.data_references(*ext)]
            texts = [(i, t) for i, t in texts if t]
            if texts:
                def agrees(hit):
                    refs = dict(new.data_references(hit, hit + (ext[1] - ext[0])))
                    return all(i in refs and new.literal(refs[i]) == t for i, t in texts)
                hits = [h for h in hits if agrees(h)]
        if hits is None: result[rva] = (None, "TOO SMALL to tell from others")
        elif len(hits) == 1: result[rva] = (hits[0], "same")
        elif not hits: result[rva] = (None, "CHANGED")
        else: candidates[rva] = hits
    # several identical functions: the one that sits where its neighbours' move says it should
    sure = sorted((o, n) for o, (n, how) in result.items() if n is not None)
    for rva, hits in candidates.items():
        if not sure:
            result[rva] = (None, f"{len(hits)} identical candidates and no neighbour to place it by")
            continue
        i = bisect.bisect_left(sure, (rva, 0))
        near = sure[min(i, len(sure) - 1)] if i == 0 or (i < len(sure) and sure[i][0] - rva < rva - sure[i - 1][0]) else sure[i - 1]
        guess = rva + (near[1] - near[0])
        best = min(hits, key=lambda h: abs(h - guess))
        result[rva] = (best, f"by place ({len(hits)} identical; {abs(best - guess):#x} from where its neighbour's move puts it)")
    # a function that is one jump: the jump, in the new exe, to where its target went
    for rva in sorted(wanted):
        target = old.jump_only(rva)
        if target is None or rva in result:
            continue
        t_ext = old.extent(target)
        t_hits = new.find(*old.signature(*t_ext)) if t_ext else None
        if not t_hits or len(t_hits) != 1:
            result[rva] = (None, f"a jump to {target:#x}, which was not found")
            continue
        lo, hi = new.text
        thunks = [a for a in range((lo + 15) & ~15, hi - 6, 16) if new.img[a] == 0xE9 and new.jump_only(a) == t_hits[0]]
        if len(thunks) == 1: result[rva] = (thunks[0], "same")
        else: result[rva] = (None, f"a jump to {target:#x}: {len(thunks)} such jumps in the new exe")
    print("\nfunctions")
    for rva in sorted(wanted):
        n, how = result[rva]
        print(f"  {rva:#10x} -> {(f'{n:#x}' if n is not None else '?'):>10}  {how:8s}  {wanted[rva]}")
    print("\nglobals (read from the same instruction of the function that refers to them)")
    new_data = {}
    for d in data:
        answer = None
        for r in d["from"]:
            n, how = result.get(r, (None, ""))
            ext = old.extent(r)
            if n is None or not ext or how != "same":
                continue
            old_refs = old.data_references(*ext)
            new_refs = dict(new.data_references(n, n + (ext[1] - ext[0])))
            for i, target in old_refs:
                if target == d["rva"] and i in new_refs:
                    answer = new_refs[i]
                    break
        note = ""
        if answer is None:
            # the function given for it changed (or none was given): any other function that refers to it and did not
            votes = {}
            for r in old.referrers(d["rva"]):
                ext = old.extent(r)
                hits = new.find(*old.signature(*ext)) if ext else None
                if not hits or len(hits) != 1:
                    continue
                new_refs = dict(new.data_references(hits[0], hits[0] + (ext[1] - ext[0])))
                for i, target in old.data_references(*ext):
                    if target == d["rva"] and i in new_refs:
                        votes[new_refs[i]] = votes.get(new_refs[i], 0) + 1
            if len(votes) == 1:
                answer = next(iter(votes))
                note = f"   (not from its own function, which changed: from {votes[answer]} reference(s) in other functions that did not, all agreeing)"
            elif votes:
                note = "   OTHER FUNCTIONS DISAGREE: " + ", ".join(f"{a:#x} x{n}" for a, n in votes.items())
        new_data[d["rva"]] = answer
        print(f"  {d['rva']:#10x} -> {(f'{answer:#x}' if answer is not None else '?'):>10}  {d['name']}" + (note if answer is not None or note else "   NOT FOUND: its function changed, or no function address is given for it"))
    print("\nthe vtable (by class name)")
    for v in vtables:
        tables = [t for t, off in new.vtables(v["what"]) if off == 0]
        new_data[v["rva"]] = tables[0] if len(tables) == 1 else None
        print(f"  {v['rva']:#10x} -> {(f'{tables[0]:#x}' if len(tables) == 1 else '?'):>10}  {v['what']}")
    print("\nmember offsets: unchanged where every function they were read from is the same, byte for byte but for addresses")
    again = []
    for o in offsets:
        hows = [result.get(r, (None, "?"))[1] for r in o["from"]]
        if o["from"] and not all(h == "same" for h in hows):
            again.append(o)
            print(f"  READ AGAIN  {o['name']} = {o['value']:#x}: " + ", ".join(f"{r:#x} {h}" for r, h in zip(o["from"], hows)))
    unsourced = sum(1 for o in offsets if not o["from"])
    print(f"  {len(offsets) - len(again) - unsourced} stand as they are; {len(again)} to read again; {unsourced} have no function address and were not looked at")
    print(f"\nthe build's numbers for bind(): TimeDateStamp {new.identity[0]:#X}, SizeOfImage {new.identity[1]:#010X}")
    # what the rows cannot do without: the functions they call, the globals, the vtable. A function that only shows
    # where a number was read from may have changed; its offsets are then in `again`.
    called = {f["rva"] for f in functions}
    missing = [f"{r:#x}" for r in sorted(called) if result[r][0] is None] + [d["name"] for d in data if new_data[d["rva"]] is None] \
        + [v["what"] for v in vtables if new_data[v["rva"]] is None]
    stale = [f"{r:#x}" for r in sorted(wanted) if r not in called and result[r][0] is None]
    if stale:
        print("\nfunctions that only show where something was read from, and changed (their `@` addresses stay as they were, and are wrong for the new exe): " + ", ".join(stale))
    print("\nEVERYTHING THE ROWS NEED WAS FOUND." if not missing and not again else f"\n{len(missing)} address(es) not found ({', '.join(missing)}) and {len(again)} offset(s) to read again: by hand, with tools/win_find.py.")
    print("An address found here is where the same bytes are, not proof that the game behaves the same: walk the screens (tools/walk.py --win).")
    if write:
        if (missing or again) and not partial:
            sys.exit("--write: not written, see above (--partial writes what was found)")
        moved = {o: n for o, (n, how) in result.items() if n is not None}
        moved.update({o: n for o, n in new_data.items() if n is not None})
        text = open(SOURCE).read()
        text = re.sub(r"0x[0-9a-f]+", lambda m: f"{moved[int(m.group(0), 16)]:#x}" if int(m.group(0), 16) >= 0x10000 and int(m.group(0), 16) in moved else m.group(0), text)
        text = re.sub(r"TimeDateStamp == 0x[0-9A-Fa-f]+ && nt->OptionalHeader\.SizeOfImage == 0x[0-9A-Fa-f]+",
                      f"TimeDateStamp == 0x{new.identity[0]:08X} && nt->OptionalHeader.SizeOfImage == 0x{new.identity[1]:08X}", text)
        open(SOURCE, "w").write(text)
        print(f"\nwritten: {SOURCE} is now for {new.identity[0]:#x} {new.identity[1]:#x}")
        names = os.path.join(os.path.dirname(old.path), "names.tsv")
        if os.path.isfile(names):
            kept = lost = 0
            with open(os.path.join(os.path.dirname(new.path), "names.tsv"), "w") as out:
                for line in open(names):
                    parts = line.rstrip("\n").split("\t")
                    rva = int(parts[0], 16)
                    if rva not in moved:
                        ext = old.extent(rva)
                        hits = new.find(*old.signature(*ext)) if ext and old.jump_only(rva) is None else None
                        if hits and len(hits) == 1: moved[rva] = hits[0]
                    if rva in moved:
                        out.write("\t".join([f"{moved[rva]:#x}"] + parts[1:]) + "\n")
                        kept += 1
                    else:
                        lost += 1
            print(f"names.tsv: {kept} names carried over, {lost} not found again")
        file_folders(old, new)
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("cmd", nargs="?", default="check", choices=["check", "port"])
    ap.add_argument("new", nargs="?", help="port: the other build's ck3.exe")
    ap.add_argument("--exe", default=EXE, help="the exe the rows were read from")
    ap.add_argument("--write", action="store_true", help="port: rewrite the source file for the new build")
    ap.add_argument("--partial", action="store_true", help="port --write: write what was found even if not everything was")
    a = ap.parse_args()
    if not os.path.isfile(a.exe):
        sys.exit(f"no Windows exe at {a.exe} (copy the game's ck3.exe there, or set CK3ACCESS_WIN_EXE)")
    if a.cmd == "check":
        sys.exit(check(Exe(a.exe)))
    if not a.new:
        sys.exit("port needs the other build's ck3.exe")
    sys.exit(port(Exe(a.exe), Exe(a.new), a.write, a.partial))


if __name__ == "__main__":
    main()
