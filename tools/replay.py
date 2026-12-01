"""The replay check: the mod's real screens run against snapshots of the game's interface, with no game running
(build/mac/ck3replay, tests/replay; a snapshot is taken by `walk.py` or `ck3.py snapshot NAME`). Each snapshot is
replayed as it was taken, and again with each key sequence `tools/replay_cases.json` gives for it; what the mod
reads, says, asks the game to do and finds unanswered is compared with what it did when last recorded. A snapshot
never moves on (no day passes in it), so a difference is the code's.

  uv run tools/replay.py                  replay every snapshot and compare; exit status 1 on any difference
  uv run tools/replay.py record [NAME...] replay and record: the outputs become the ones to compare with
  uv run tools/replay.py only NAME...     replay only these, comparing
  uv run tools/replay.py show NAME [KEYS] print one replay's whole output
  uv run tools/replay.py fidelity [NAME...]
                                          the replay's reading against the reading the game gave when the snapshot was
                                          taken: right after taking one, with the code that took it, they must be the
                                          same (walk.py runs this). Later, the code has moved on and they may differ.

Snapshots and recorded outputs hold the game's text and this machine's saves: they live in the install folder
(CK3ACCESS_DIR/snapshots), never in the repo. With no snapshots there, there is nothing to check (and it says so)."""
import difflib, json, os, re, subprocess, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ck3

SNAPSHOTS = os.path.join(ck3.DEST, "snapshots")
RECORDED = os.path.join(SNAPSHOTS, "recorded")
CASES = os.path.join(ck3.ROOT, "tools", "replay_cases.json")
BINARY = os.path.join(ck3.ROOT, "build", "mac", "ck3replay")
COMPARED = ["reading", "spoken", "game calls", "not recorded", "log"]


def build():
    r = subprocess.run(["cmake", "--build", os.path.join(ck3.ROOT, "build", "mac"), "--target", "ck3replay"],
                       capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit("BUILD FAILED: nothing was replayed\n" + (r.stdout + r.stderr)[-3000:])


def snapshots():
    if not os.path.isdir(SNAPSHOTS):
        return []
    return sorted(f[:-5] for f in os.listdir(SNAPSHOTS) if f.endswith(".json"))


def cases_of(name):
    """("", key sequences...) for a snapshot: as taken, then each case of replay_cases.json."""
    extra = []
    if os.path.isfile(CASES):
        extra = json.load(open(CASES)).get(name, [])
    return [""] + extra


def run(name, keys=""):
    """One replay. `keys` as `ck3.py key` takes them, space-separated; a case "fail:SCREEN keys..." first makes that
    screen report a missing part (`core fail_screen`), to replay its giving up; a case "mod:SPEC keys..." first
    changes the snapshot as another mod of the game's interface would (tests/replay/fake_game.h, mutate: renamed,
    removed and added widgets), to replay how the screen copes."""
    cmd = [BINARY, os.path.join(SNAPSHOTS, name + ".json")]
    if keys.startswith("fail:"):
        screen, _, keys = keys[len("fail:"):].partition(" ")
        cmd += ["--fail", screen]
    if keys.startswith("mod:"):
        spec, _, keys = keys[len("mod:"):].partition(" ")
        cmd += ["--mod", spec]
    if keys:
        cmd += ["--keys", keys]
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
    if r.returncode != 0:
        return {"error": f"ck3replay failed ({r.returncode}): {r.stderr.strip()[-500:]}"}
    sections, cur = {}, None
    for line in r.stdout.splitlines():
        if line.startswith("== "):
            cur = line[3:]
            sections[cur] = []
        elif cur is not None:
            sections[cur].append(line)
    return sections


def case_file(name, keys):
    tag = "" if not keys else "__" + re.sub(r"[^a-z0-9+]+", "_", keys.lower()).strip("_")
    return os.path.join(RECORDED, name + tag + ".txt")


def compared_text(sections):
    if "error" in sections:
        return sections["error"] + "\n"
    out = []
    for s in COMPARED:
        out.append("== " + s)
        out.extend(sections.get(s, []))
    return "\n".join(out) + "\n"


def fidelity(names):
    differ = 0
    for name in names:
        s = run(name)
        if "error" in s:
            print(f"FAIL  {name}: {s['error']}")
            differ += 1
            continue
        game, replay = s.get("reading in the game", []), s.get("reading", [])
        if game == replay:
            print(f"same  {name}: the replay reads it as the game did")
            continue
        differ += 1
        print(f"DIFF  {name}: the replay does not read it as the game did")
        for line in list(difflib.unified_diff(game, replay, "game", "replay", lineterm="", n=1))[:60]:
            print("        " + line[:300])
        missing = s.get("not recorded", [])
        if missing:
            print(f"        not recorded ({len(missing)}): " + "; ".join(missing[:8]))
    return differ


def main():
    args = sys.argv[1:]
    mode = args[0] if args and args[0] in ("record", "only", "show", "fidelity") else ""
    names = args[1:] if mode else []
    build()
    if mode == "show":
        s = run(names[0], " ".join(names[1:]))
        for k, v in s.items():
            print("== " + k if k != "error" else v)
            if k != "error":
                print("\n".join(v))
        return
    every = snapshots()
    if not every:
        print(f"no snapshots in {SNAPSHOTS}: nothing to replay (`walk.py` takes them)")
        return
    unknown = [n for n in names if n not in every]
    if unknown:
        sys.exit("no such snapshot: " + ", ".join(unknown) + f" (there are: {', '.join(every)})")
    chosen = names or every
    if mode == "fidelity":
        differ = fidelity(chosen)
        print(f"{len(chosen) - differ} of {len(chosen)} snapshots replay as the game read them")
        sys.exit(1 if differ else 0)
    os.makedirs(RECORDED, exist_ok=True)
    total = differ = 0
    for name in chosen:
        for keys in cases_of(name):
            total += 1
            label = name + (f" [{keys}]" if keys else "")
            text = compared_text(run(name, keys))
            path = case_file(name, keys)
            if mode == "record":
                with open(path, "w") as f:
                    f.write(text)
                continue
            if not os.path.isfile(path):
                print(f"NEW   {label}: nothing recorded (`replay.py record {name}`)")
                differ += 1
                continue
            old = open(path).read()
            if old == text:
                print(f"same  {label}")
                continue
            differ += 1
            print(f"DIFF  {label}")
            for line in list(difflib.unified_diff(old.splitlines(), text.splitlines(), "recorded", "now", lineterm="", n=1))[:60]:
                print("        " + line[:300])
    if mode == "record":
        return print(f"recorded {total} replays of {len(chosen)} snapshots in {RECORDED}")
    print(f"{total - differ} of {total} replays are as recorded" + ("" if not differ else f"; {differ} DIFFER"))
    sys.exit(1 if differ else 0)


if __name__ == "__main__":
    main()
