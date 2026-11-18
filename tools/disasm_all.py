"""Disassemble EVERY function of the game once, into text files under build/disasm/<arch>/, so that reading a
function or searching all of them (who writes `[x0, #0x418]`? who calls `SetFocus`?) is a file read or a grep and
never a wait. Run it once per game build, in the background; it takes a few minutes on all cores.

  uv run tools/disasm_all.py                 everything
  uv run tools/disasm_all.py REGEX           only the source files whose path matches (pdx_gui, source/interface)

One .s file per source file of the game, at the source file's own path (the debug map says which source file each
function came from): build/disasm/arm64/cw/clausewitz/pdx_gui/pdx_gui_editbox.cpp.s. Functions the debug map does
not cover go to _unknown/<first five hex digits of the address>.s. Each function is printed as `disasm.py` prints
it: the header, the `entry:` line saying how it must be called, the whole body, the end marker.
index.tsv lists every function: address, size, file, line, name (`disasm.py --where NAME` searches it).

Derived from Paradox's binary: build/ is gitignored, never commit any of it. Rerun after a game patch (after
`sym.py dump`)."""
import argparse, multiprocessing, os, re, shutil, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import disasm, macho, sym

D = None    # the Disassembler, made once and shared with the worker processes by fork


def out_dir(arch):
    return os.path.join(sym.ROOT, "build", "disasm", arch)


def relative(source):
    """The path a source file's functions are written under."""
    for marker in ("/titus/", "/builds/"):
        i = source.find(marker)
        if i >= 0:
            return source[i + len(marker):]
    return source.lstrip("/")


def work(job):
    path, functions = job
    full = os.path.join(out_dir(D.arch), path)
    os.makedirs(os.path.dirname(full), exist_ok=True)
    index, line = [], 1
    with open(full, "w") as f:
        for addr, name in functions:
            try:
                text = D.function(addr, name)
            except Exception as e:   # one function that will not decode must not lose the file
                text = [f"=== {addr:#x}  {name}", f"    could not be disassembled: {e}"]
            index.append(f"{addr:x}\t{D.size_of(addr):x}\t{path}\t{line}\t{name}")
            f.write("\n".join(text) + "\n\n")
            line += len(text) + 1
    return index


def main():
    global D
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("regex", nargs="?", default="")
    ap.add_argument("--arch", default="arm64", choices=sorted(macho.CPU))
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 4) - 2))
    a = ap.parse_args()
    started = time.time()
    rx = re.compile(a.regex) if a.regex else None
    D = disasm.Disassembler(a.arch)

    # which source file each function address belongs to (the first one named, for bodies the linker folded)
    source_of = {}
    with open(sym.need(a.arch)["sources"]) as f:
        for row in f:
            addr, size, obj, source, name = row.rstrip("\n").split("\t", 4)
            source_of.setdefault(int(addr, 16), source or obj)
    files = {}
    seen = set()
    for addr, t, size, name in sym.rows(a.arch):
        if t not in "tT" or addr in seen or sym.COLD.search(name):
            continue
        seen.add(addr)
        source = source_of.get(addr)
        path = relative(source) + ".s" if source else f"_unknown/{addr:x}"[:-4] + ".s"
        if rx and not rx.search(path):
            continue
        files.setdefault(path, []).append((addr, D.table.best.get(addr, name)))
    jobs = sorted(files.items(), key=lambda j: -len(j[1]))
    total = sum(len(v) for v in files.values())
    print(f"{total} functions in {len(jobs)} files, {a.jobs} processes", flush=True)

    out = out_dir(a.arch)
    if not rx and os.path.isdir(out):
        shutil.rmtree(out)
    os.makedirs(out, exist_ok=True)
    index, done = [], 0
    with multiprocessing.get_context("fork").Pool(a.jobs) as pool:
        for rows in pool.imap_unordered(work, jobs, chunksize=1):
            index += rows
            done += len(rows)
            if done * 20 // total != (done - len(rows)) * 20 // total:
                print(f"  {done * 100 // total}%  {int(time.time() - started)} s", flush=True)
    index_path = os.path.join(out, "index.tsv")
    if rx and os.path.isfile(index_path):   # a partial run replaces only its own files' rows
        mine = set(files)
        with open(index_path) as f:
            index += [row.rstrip("\n") for row in f if row.split("\t", 3)[2] not in mine]
    index.sort(key=lambda row: int(row.split("\t", 1)[0], 16))
    with open(index_path, "w") as f:
        f.write("\n".join(index) + "\n")
    with open(os.path.join(out, "info.txt"), "w") as f:
        f.write(f"binary {sym.stamp()}\nfunctions {len(index)}\n")
    print(f"done: {len(index)} functions indexed in {int(time.time() - started)} s -> {out}", flush=True)


if __name__ == "__main__":
    main()
