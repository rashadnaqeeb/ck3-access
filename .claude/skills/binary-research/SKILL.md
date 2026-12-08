---
name: binary-research
description: Finding things in the game's program files without running them - symbols, disassembly, vtables, cross references and the .gui files on the Mac (tools/sym.py, disasm.py, disasm_all.py, vtable.py, xref.py, gui.py, bindings.py, layout_check.py), and their Windows counterparts (win_find.py, win_vtable.py, win_rtti_dump.py). Use when reverse engineering a function, a member offset, a class or a widget for the binding.
---

# Reading the game's binaries

Before calling anything or taking an offset, read `.claude/rules/binding.md` ("Read the whole function"). Results
go into `docs/game-facts.md` (the fact, the function or file it was read from, and whether it was seen live), with
the evidence in `docs/re_mac_binary.md`. Nothing these tools print about Paradox's files goes into the repo.

## The Mac binary (the guide: it carries every function's real name)

- `uv run tools/sym.py dump`: the symbol table as text in `build/symbols/` (8 s, 670 MB; rerun after every game
  patch; the other tools warn when the binary is newer than the dump). `sym.py find REGEX [-t tT] [-c] [-i]`
  searches demangled names; `sym.py class NAME` lists a class's vtable and member functions; `sym.py src REGEX`
  lists functions by source file or library; `sym.py mangled NAME` prints the mangled names the binding asks the
  loader for. The `.tsv` files are plain text: Grep works on them directly.
- `uv run tools/disasm.py NAME|0xADDR`: one function, **always whole and nothing after it**, with calls, branches,
  string literals and data references annotated. Its `entry:` line says which argument registers the function reads
  before writing them, followed through tail calls, and shouts when it reads x8 (it returns an object through the
  caller's buffer). The name must match one function; parameters disambiguate overloads. `--where NAME` gives the
  file and line in the full dump.
- `uv run tools/disasm_all.py`: every function of the game (599,366) written that way into `build/disasm/arm64/`,
  one `.s` file per source file of the game at its own path, in 22 seconds (1.6 GB; rerun after a game patch,
  after `sym.py dump`). Read functions there with Read, search all of them with Grep (who writes `#0x418]`, who
  calls `SetFocus`).
- `uv run tools/vtable.py CLASS [filter]`: the virtual table slot by slot with function names and the byte offset a
  call site uses.
- `uv run tools/xref.py NAME`: every direct call or jump to a function and every vtable slot holding it.
- `uv run tools/gui.py`: the game's interface files and words: `find NAME`, `outline FILE [FROM TO]` (the lines that
  say what a window is made of), `block FILE LINE` (one widget, complete), `type NAME` (a .gui type's definition),
  `loc KEY [--all]`, `text WORDS` (keys by what they say).
- `uv run tools/bindings.py [PATH]`: every name of the game the mod's source asks for, with what it is and, for a
  function, its `entry:` line. Run it after adding a binding; it fails on a name the game lacks.
- `uv run tools/layout_check.py [-v]`: every offset in `src/mac/game_binding.cpp` must appear in the code of the
  function its line names; numbers that are not offsets in code (flag bits, a vtable slot, enum values) are listed
  as NOT CHECKED. Passing is necessary, not sufficient.
- `tools/macho.py`: the Mach-O reader the others share (slices, symbols in file order, stubs, chained fixups).
- `sample ck3 2 -file out.txt` on a running game: every thread's stack with real names.

## Traps

- Identical functions are folded into one address: a body that only returns carries 41,438 names. A name does not
  identify a folded address, a hook there hits every one of them, and callers listed for it are callers of all.
- Pointers stored in the file (vtables, the GOT) are chained-fixup encoded, not addresses. Use `vtable.py` or
  `macho.MachO.pointer`.
- Xcode's `llvm-objdump` on the universal binary takes minutes and ignored its address-range options. Use
  `tools/disasm.py`.
- Addresses are the file's preferred ones (image base 0x100000000); at run time add the image slide.

## Windows (`build/windows/ck3.exe`, RTTI class names only)

- Each function or member is found with the Mac as the guide, and its row says how: the strings a function
  mentions, vtable walks side by side, calls from an already matched function, offsets read from a matched
  function's code. Every row records `@0xADDRESS` of the function its number was read from.
- `uv run tools/win_match.py build` (20 s; once per build, after the Mac's two dumps, on the same build) matches some
  24,000 functions by itself; `find REGEX` looks one up, `who NAME` and `data NAME` rank candidates for a function or
  a global that did not match, `side NAME` lists both bodies. `win_find.py fn` shows its names as `~name`. "strings"
  and "vtable" matches are mostly right, "calls" ones with a low score often not.
- `uv run tools/win_find.py` does the Windows side (`str`, `ref`, `fn`, `bytes`, `vt`, `name`).
- `uv run tools/win_vtable.py CLASS [filter]` walks a class's Windows vtable beside the Mac one (slot, size, trivial
  shape, Mac name) and flags disagreements. First results, read from the exe: past the destructor a Windows slot i
  is Mac slot i + 1 (`CPdxGuiWidget` 71 slots against 72); `GetText` is Windows slot 74 and the text is at +0x450;
  the widget name is at +0x1b8.
- `uv run tools/win_rtti_dump.py build/windows/ck3.exe` lists every class and vtable from RTTI into
  `build/windows/rtti-map.txt` (it caps method counts at 64).
- From the exploratory phase and not rerun: `tools/win_disasm.py` (its hardcoded vtable RVAs are the June 2026
  build's), `tools/win/build-proxy.sh` and `deploy-proxy.sh` (Git Bash on Windows).
- **A batch works in parallel**: finding forty things in the Windows exe took four sub-agents twelve minutes from one
  written brief (static analysis only; the brief is the method in `docs/platforms.md` plus what was already known).
  On 2026-12-08 some 150 took six agents eight minutes, with `win_match.py` first (the brief is
  `build/windows/BRIEF.md`). Check every result live: a wrong address is called inside the game.
