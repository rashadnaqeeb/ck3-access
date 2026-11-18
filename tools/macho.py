"""Just enough Mach-O for the recon tools: one slice of the game's universal binary, read straight from disk.
Segments and sections, the symbol table in file order (which keeps the debug map's grouping), import stubs, and the
chained-fixup encoding of pointers stored in the file (vtable slots are not plain addresses on disk). Stdlib only.
Used by sym.py, disasm.py and vtable.py; nothing here needs the game running."""
import mmap, struct

CPU = {"arm64": 0x0100000C, "x86_64": 0x01000007}
LC_SEGMENT_64, LC_SYMTAB, LC_DYSYMTAB, LC_UUID, LC_CHAINED_FIXUPS = 0x19, 0x2, 0xB, 0x1B, 0x80000034
N_STAB, N_TYPE, N_EXT, N_SECT = 0xE0, 0x0E, 0x01, 0x0E
N_GSYM, N_FUN, N_STSYM, N_BNSYM, N_ENSYM, N_SO, N_OSO = 0x20, 0x24, 0x26, 0x2E, 0x4E, 0x64, 0x66


class Section:
    __slots__ = ("name", "seg", "addr", "size", "offset", "flags", "reserved1", "reserved2")

    def __init__(self, *a):
        self.name, self.seg, self.addr, self.size, self.offset, self.flags, self.reserved1, self.reserved2 = a


class MachO:
    def __init__(self, path, arch="arm64"):
        self.path, self.arch = path, arch
        self.f = open(path, "rb")
        self.m = mmap.mmap(self.f.fileno(), 0, access=mmap.ACCESS_READ)
        self.base = self._slice_offset(arch)        # file offset of this architecture's Mach-O
        magic, cpu, _, _, ncmds, _, _, _ = struct.unpack_from("<IiiIIIII", self.m, self.base)
        if magic != 0xFEEDFACF:
            raise ValueError(f"not a 64-bit Mach-O at {self.base:#x}")
        self.segments, self.sections, self.uuid = [], [], ""
        self.symoff = self.nsyms = self.stroff = self.strsize = 0
        self.indirectsymoff = self.nindirectsyms = 0
        self._fixups = None
        off = self.base + 32
        for _ in range(ncmds):
            cmd, size = struct.unpack_from("<II", self.m, off)
            if cmd == LC_SEGMENT_64:
                name, vmaddr, vmsize, fileoff, filesize, _, _, nsects, _ = struct.unpack_from("<16sQQQQiiII", self.m, off + 8)
                self.segments.append((name.rstrip(b"\0").decode(), vmaddr, vmsize, fileoff, filesize))
                for i in range(nsects):
                    s = struct.unpack_from("<16s16sQQIIIIIIII", self.m, off + 72 + 80 * i)
                    self.sections.append(Section(s[0].rstrip(b"\0").decode(), s[1].rstrip(b"\0").decode(), s[2], s[3], s[4], s[8], s[9], s[10]))
            elif cmd == LC_SYMTAB:
                self.symoff, self.nsyms, self.stroff, self.strsize = struct.unpack_from("<IIII", self.m, off + 8)
            elif cmd == LC_DYSYMTAB:
                self.indirectsymoff, self.nindirectsyms = struct.unpack_from("<II", self.m, off + 56)
            elif cmd == LC_UUID:
                self.uuid = self.m[off + 8:off + 24].hex().upper()
            elif cmd == LC_CHAINED_FIXUPS:
                self._fixups = struct.unpack_from("<II", self.m, off + 8)
            off += size
        self.image_base = next(v for n, v, *_ in self.segments if n == "__TEXT")
        self._fixup_info = None

    def _slice_offset(self, arch):
        magic, n = struct.unpack_from(">II", self.m, 0)
        if magic != 0xCAFEBABE:
            return 0                                 # a thin file
        for i in range(n):
            cpu, _, offset, _, _ = struct.unpack_from(">IIIII", self.m, 8 + 20 * i)
            if cpu == CPU[arch]:
                return offset
        raise ValueError(f"no {arch} slice in {self.path}")

    # --- addresses -------------------------------------------------------------------------------------------------
    def fileoff(self, addr):
        """File offset of a virtual address, or None where the address has no bytes on disk (bss)."""
        for _, vmaddr, _, fileoff, filesize in self.segments:
            if vmaddr <= addr < vmaddr + filesize:
                return self.base + fileoff + (addr - vmaddr)
        return None

    def read(self, addr, n):
        o = self.fileoff(addr)
        return b"" if o is None else self.m[o:o + n]

    def u64(self, addr):
        b = self.read(addr, 8)
        return struct.unpack("<Q", b)[0] if len(b) == 8 else None

    def cstring(self, addr, limit=200):
        o = self.fileoff(addr)
        if o is None:
            return None
        end = self.m.find(b"\0", o, o + limit)
        raw = self.m[o:end if end >= 0 else o + limit]
        try:
            return raw.decode("utf-8")
        except UnicodeDecodeError:
            return None

    def section_at(self, addr):
        for s in self.sections:
            if s.addr <= addr < s.addr + s.size:
                return s
        return None

    def section(self, name):
        return next((s for s in self.sections if s.name == name), None)

    # --- symbols ---------------------------------------------------------------------------------------------------
    def name_at(self, strx):
        o = self.base + self.stroff + strx
        return self.m[o:self.m.find(b"\0", o)].decode("utf-8", "replace")

    def symbols(self):
        """Every symbol-table entry in file order: (name, n_type, n_sect, n_desc, n_value). Debug-map entries
        (n_type & N_STAB) come grouped per object file: N_SO source dir, N_SO source file, N_OSO object, then that
        object's N_FUN pairs (a named entry with the address, then an unnamed one whose value is the size)."""
        base = self.base + self.symoff
        strs = self.base + self.stroff
        m = self.m
        for strx, typ, sect, desc, value in struct.iter_unpack("<IBBHQ", m[base:base + 16 * self.nsyms]):
            o = strs + strx
            yield m[o:m.find(b"\0", o)].decode("utf-8", "replace"), typ, sect, desc, value

    def stubs(self):
        """address -> imported symbol name, for every entry of __stubs (the `bl` targets of calls into dylibs)."""
        out = {}
        s = self.section("__stubs")
        if not s or not s.reserved2:
            return out
        for i in range(s.size // s.reserved2):
            idx = struct.unpack_from("<I", self.m, self.base + self.indirectsymoff + 4 * (s.reserved1 + i))[0]
            if idx < self.nsyms:
                strx = struct.unpack_from("<I", self.m, self.base + self.symoff + 16 * idx)[0]
                out[s.addr + i * s.reserved2] = self.name_at(strx)
        return out

    # --- chained fixups --------------------------------------------------------------------------------------------
    def _load_fixups(self):
        """Pointer format per segment and the import table, from LC_DYLD_CHAINED_FIXUPS."""
        if self._fixup_info is not None:
            return self._fixup_info
        formats, imports = {}, []
        if self._fixups:
            d = self.base + self._fixups[0]
            _, starts_off, imports_off, symbols_off, n_imports, imports_format, _ = struct.unpack_from("<IIIIIII", self.m, d)
            seg_count = struct.unpack_from("<I", self.m, d + starts_off)[0]
            for i in range(seg_count):
                so = struct.unpack_from("<I", self.m, d + starts_off + 4 + 4 * i)[0]
                if so:
                    _, _, pointer_format, seg_offset = struct.unpack_from("<IHHQ", self.m, d + starts_off + so)
                    formats[self.image_base + seg_offset] = pointer_format
            for i in range(n_imports):
                if imports_format == 3:              # DYLD_CHAINED_IMPORT_ADDEND64 (what ck3 uses): 16 bytes,
                    name_off = struct.unpack_from("<Q", self.m, d + imports_off + 16 * i)[0] >> 32   # name in the top 32 bits
                else:                                # DYLD_CHAINED_IMPORT (4 bytes) / _ADDEND (8): name in the top 23 of 32
                    step = 4 if imports_format == 1 else 8
                    name_off = struct.unpack_from("<I", self.m, d + imports_off + step * i)[0] >> 9
                o = d + symbols_off + name_off
                imports.append(self.m[o:self.m.find(b"\0", o)].decode("utf-8", "replace"))
        self._fixup_info = (formats, imports)
        return self._fixup_info

    def pointer(self, addr):
        """Decode the 8 bytes stored at addr as dyld will see them after fixing up: ("rebase", target address),
        ("bind", imported symbol name), or ("raw", value) outside any fixed-up segment."""
        raw = self.u64(addr)
        if raw is None:
            return ("none", 0)
        formats, imports = self._load_fixups()
        seg = next((v for _, v, sz, *_ in self.segments if v <= addr < v + sz), None)
        fmt = formats.get(seg)
        if fmt not in (2, 6) or raw == 0:            # DYLD_CHAINED_PTR_64 / _64_OFFSET are what this binary uses
            return ("raw", raw)
        if raw >> 63:
            # A fixed-up slot and a plain negative number (a vtable's "offset to top") both have the top bit set;
            # this does not walk the chains, so an ordinal past the import table is taken to mean a plain number.
            ordinal = raw & 0xFFFFFF
            return ("bind", imports[ordinal]) if ordinal < len(imports) else ("raw", raw)
        target = (raw & 0xFFFFFFFFF) | (((raw >> 36) & 0xFF) << 56)
        return ("rebase", target + (self.image_base if fmt == 6 else 0))
