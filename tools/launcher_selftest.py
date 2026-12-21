"""The launcher's self-test: the app driven through every window by its own key events, in a made-up game, Workshop
and user folder, then every file Play wrote checked against what the game reads (src/launcher/model.h).

    uv run tools/launcher_selftest.py          the Mac app (build/mac/CK3 Access.app; build it first)
    uv run tools/launcher_selftest.py --win    the Windows app, in the VM (tools/win/build.ps1 first: it builds the launcher)
    add -v to print the whole transcript

The app never activates and its windows are off-screen (Mac) or on the VM's own desktop (Windows): nothing reaches the
desktop's keyboard. The game is not started; the app prints what it would start. The made-up world is written under
build/launcher-selftest/, which the VM sees through the shared folder."""
import json, os, shutil, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WIN = "--win" in sys.argv[1:]
VERBOSE = "-v" in sys.argv[1:]
BASE = ROOT / "build" / "launcher-selftest" / ("win" if WIN else "mac")

# The keys pressed, in order, and what each must leave focused ("[window] what").
STEPS = [
    (None, "[CK3 Access] text Crusader Kings III, version 1.21.0 (Florin)"),
    ("down", "[CK3 Access] button Playset: Default"),
    ("down", "[CK3 Access] button DLC: 2 of 3 active"),
    ("down", "[CK3 Access] button Mods: 1 of 4 active"),
    ("down", "[CK3 Access] button Play"),
    ("down", "[CK3 Access] button Play"),
    ("home", "[CK3 Access] text Crusader Kings III, version 1.21.0 (Florin)"),
    ("end", "[CK3 Access] button Play"),
    ("up", "[CK3 Access] button Mods: 1 of 4 active"),
    ("shift+tab", "[CK3 Access] button DLC: 2 of 3 active"),
    ("tab", "[CK3 Access] button Mods: 1 of 4 active"),
    ("space", "[Mods] list Active mods, in load order 1/1: Zeta Events, made for the current version"),
    ("tab", "[Mods] list Inactive mods 1/3: Alpha Names, made for version 1.19.*"),
    ("type:B", "[Mods] list Inactive mods 2/3: Beta Local"),
    ("home", "[Mods] list Inactive mods 1/3: Alpha Names, made for version 1.19.*"),
    ("enter", "[Mods] list Inactive mods 1/2: Beta Local"),
    ("down", "[Mods] list Inactive mods 2/2: \u00c9lan Plus, made for the current version"),
    ("enter", "[Mods] list Inactive mods 1/1: Beta Local"),
    ("shift+tab", "[Mods] list Active mods, in load order 1/3: Zeta Events, made for the current version"),
    ("shift+down", "[Mods] list Active mods, in load order 2/3: Zeta Events, made for the current version"),
    ("shift+end", "[Mods] list Active mods, in load order 3/3: Zeta Events, made for the current version"),
    ("shift+end", "[Mods] list Active mods, in load order 3/3: Zeta Events, made for the current version"),
    ("shift+home", "[Mods] list Active mods, in load order 1/3: Zeta Events, made for the current version"),
    ("end", "[Mods] list Active mods, in load order 3/3: \u00c9lan Plus, made for the current version"),
    ("home", "[Mods] list Active mods, in load order 1/3: Zeta Events, made for the current version"),
    ("space", "[Mods] list Active mods, in load order 1/2: Alpha Names, made for version 1.19.*"),
    ("escape", "[CK3 Access] button Mods: 2 of 4 active"),
    ("cmd+up", "[CK3 Access] text Crusader Kings III, version 1.21.0 (Florin)"),
    ("cmd+down", "[CK3 Access] button Play"),
    ("up", "[CK3 Access] button Mods: 2 of 4 active"),
    ("up", "[CK3 Access] button DLC: 2 of 3 active"),
    ("enter", "[DLC] list Active DLC 1/2: Garments of the Holy Roman Empire"),
    ("enter", "[DLC] list Active DLC 1/1: The Northern Lords"),
    ("tab", "[DLC] list Inactive DLC 1/2: Garments of the Holy Roman Empire"),
    ("down", "[DLC] list Inactive DLC 2/2: Royal Court"),
    ("enter", "[DLC] list Inactive DLC 1/1: Garments of the Holy Roman Empire"),
    ("shift+up", "[DLC] list Inactive DLC 1/1: Garments of the Holy Roman Empire"),
    ("escape", "[CK3 Access] button DLC: 2 of 3 active"),
    ("up", "[CK3 Access] button Playset: Default"),
    ("enter", "[Playsets] list Playsets 1/1: Default"),
    ("tab", "[Playsets] button New playset"),
    ("enter", "[alert New playset] edit Playset name = Playset 2"),
    ("selectall", "[alert New playset] edit Playset name = Playset 2"),
    ("type:Vanilla", "[alert New playset] edit Playset name = Vanilla"),
    ("enter", "[CK3 Access] button Playset: Vanilla"),
    ("down", "[CK3 Access] button DLC: 3 of 3 active"),
    ("down", "[CK3 Access] button Mods: 0 of 4 active"),
    ("home", "[CK3 Access] text Crusader Kings III, version 1.21.0 (Florin)"),
    ("down", "[CK3 Access] button Playset: Vanilla"),
    ("enter", "[Playsets] list Playsets 2/2: Vanilla"),
    ("tab", "[Playsets] button New playset"),
    ("tab", "[Playsets] button Rename playset"),
    ("enter", "[alert Rename playset] edit Playset name = Vanilla"),
    ("selectall", "[alert Rename playset] edit Playset name = Vanilla"),
    ("type:default", "[alert Rename playset] edit Playset name = default"),
    ("enter", "[alert There is already a playset called default.] *"),
    ("enter", "[Playsets] button Rename playset"),
    ("tab", "[Playsets] button Delete playset"),
    ("enter", "[alert Delete the playset Vanilla?] *"),
    ("enter", "[Playsets] list Playsets 1/1: Default"),
    ("enter", "[CK3 Access] button Playset: Default"),
    ("end", "[CK3 Access] button Play"),
    ("enter", None),  # Play: the app prints what it would start and quits
]

# Lines the app prints besides the focus readings, which must all be there, in this order.
EVENTS = [
    "say: Beta Local",               # Alpha switched on: Beta takes its row
    "say: Beta Local",               # Elan, the last row, switched on: up one, to Beta
    "announce: 2 of 3",
    "announce: 3 of 3",
    "announce: 1 of 3",
    "say: Alpha Names, made for version 1.19.*",  # Zeta switched off
    "say: The Northern Lords",        # Garments switched off
    "say: Garments of the Holy Roman Empire",  # Royal Court switched on, from the last row
    "alert: There is already a playset called default.",
    "play:",
]


def put(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(text.encode("utf-8"))


def world():
    if BASE.exists():
        shutil.rmtree(BASE)
    game = BASE / "steamapps" / "common" / "Crusader Kings III"
    workshop = BASE / "steamapps" / "workshop" / "content" / "1158310"
    user = BASE / "Documents" / "Paradox Interactive" / "Crusader Kings III"
    install = BASE / "install"
    exe = "../binaries/ck3.exe" if WIN else "../binaries/ck3.app/Contents/MacOS/ck3"
    put(game / "launcher" / "launcher-settings.json", json.dumps({
        "displayName": "Crusader Kings III", "version": "1.21.0 (Florin)", "rawVersion": "1.21.0",
        "gameDataPath": "%USER_DOCUMENTS%/Paradox Interactive/Crusader Kings III" if WIN else "~/Documents/Paradox Interactive/Crusader Kings III",
        "exePath": exe, "exeArgs": ["-gdpr-compliant"]}))
    put((game / "launcher" / exe).resolve(), "")
    put(game / "game" / "dlc" / "dlc001_preorder" / "dlc001.dlc", 'name = "Garments of the Holy Roman Empire"\n')
    put(game / "game" / "dlc" / "dlc003_fp1" / "dlc003.dlc", 'name = "The Northern Lords"\n')
    put(game / "game" / "dlc" / "dlc004_ep1" / "dlc004.dlc", 'name = "Royal Court"\n')
    put(workshop / "100" / "descriptor.mod", 'name="Zeta Events"\nsupported_version="1.21.*"\nremote_file_id="100"\n')
    put(workshop / "200" / "descriptor.mod",
        'version="1"\ntags={\n\t"Gameplay"\n}\nname="Alpha Names"\nsupported_version="1.19.*"\n'
        'path="C:/Users/Owner/Documents/Paradox Interactive/Crusader Kings III/mod/alpha"')
    put(workshop / "300" / "\u00c9lan+.mod", 'name="\u00c9lan Plus"\nsupported_version="1.21.0"\n')
    (user / "mod" / "local_one").mkdir(parents=True)
    put(user / "mod" / "local_one.mod", 'name="Beta Local"\npath="mod/local_one"\n')
    put(user / "pdx_settings.txt", '"language"={\n\tversion=0\n\tvalue="l_english"\n}\n')
    put(user / "dlc_load.json", '{"enabled_mods":["mod/ugc_100.mod"],"disabled_dlcs":["dlc/dlc004_ep1/dlc004.dlc"]}')
    put(install / ("ck3access_loader.dll" if WIN else "libck3access_loader.dylib"), "")
    return game, workshop, user, install


def run_mac(game, workshop, user, install, keys):
    app = ROOT / "build" / "mac" / "CK3 Access.app" / "Contents" / "MacOS" / "CK3 Access"
    if not app.exists():
        sys.exit(f"{app} is not built: cmake --build build/mac --target ck3access_launcher")
    env = dict(os.environ, CK3ACCESS_LAUNCHER_GAME_DIR=str(game), CK3ACCESS_LAUNCHER_USER_DIR=str(user),
               CK3ACCESS_LAUNCHER_WORKSHOP_DIR=str(workshop), CK3ACCESS_DIR=str(install),
               CK3ACCESS_LOCALE_DIR=str(ROOT / "locale"))
    r = subprocess.run([str(app), "--selftest", ",".join(keys)], env=env, capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout, r.stderr


def winpath(p):
    """The VM sees the Mac's Documents at the same place under C:\\Users\\rashadnaqeeb."""
    return "C:\\Users\\rashadnaqeeb\\" + str(Path(p).relative_to(Path.home())).replace("/", "\\")


def run_win(game, workshop, user, install, keys):
    args = ["vmps", "tools/win/launcher_selftest.ps1", "-Game", winpath(game), "-User", winpath(user),
            "-Workshop", winpath(workshop), "-Install", winpath(install), "-Locale", winpath(ROOT / "locale"),
            "-Steps", ",".join(keys), "-Transcript", winpath(BASE / "transcript.txt")]
    r = subprocess.run(args, cwd=ROOT, capture_output=True, text=True, timeout=240, encoding="utf-8", errors="replace")
    out = (BASE / "transcript.txt").read_text(encoding="utf-8") if (BASE / "transcript.txt").exists() else ""
    return r.returncode, out.replace("\r\n", "\n"), r.stdout + r.stderr


def main():
    game, workshop, user, install = world()
    # Command with Up and Down are the Mac's Home and End; Windows has the keys themselves.
    win_keys = {"cmd+up": "home", "cmd+down": "end"}
    steps = [(win_keys.get(k, k) if WIN else k, w) for k, w in STEPS]
    keys = [k for k, _ in steps if k]
    code, out, err = (run_win if WIN else run_mac)(game, workshop, user, install, keys)
    lines = [l for l in out.split("\n") if l]
    if VERBOSE:
        print("\n".join(lines))
    problems = []
    if code != 0:
        problems.append(f"exit code {code}: {err.strip()[-800:]}")
    readings = [l for l in lines if l.startswith("[")]
    for i, (key, want) in enumerate(steps):
        if want is None:
            continue
        got = readings[i] if i < len(readings) else "(nothing)"
        ok = got == want or (want.endswith("*") and got.startswith(want[:-1]))
        if not ok:
            problems.append(f"after step {i} ({key}): wanted {want!r}, got {got!r}")
    events = [l for l in lines if l.startswith(("announce:", "say:", "alert:", "play:"))]
    for l in lines:
        if l.startswith(("ROW SHOWS", "NO ROW DRAWN")):
            problems.append(l)
    at = 0
    # On Windows the list box's own selection event says a moved mod's new place ("3 of 7"): no announcement of ours.
    for want in [e for e in EVENTS if not (WIN and e.startswith(("announce:", "say:")))]:
        while at < len(events) and not events[at].startswith(want):
            at += 1
        if at == len(events):
            problems.append(f"missing, in order: {want!r} (events: {events})")
            break
        at += 1
    if any(l.startswith("UNKNOWN") for l in lines):
        problems.append("an unknown step: " + next(l for l in lines if l.startswith("UNKNOWN")))

    play = next((l for l in lines if l.startswith("play:")), "")
    loader = install / ("ck3access_loader.dll" if WIN else "libck3access_loader.dylib")
    if "-gdpr-compliant" not in play:
        problems.append(f"the game's arguments: {play!r}")
    if not WIN and f"DYLD_INSERT_LIBRARIES={loader}" not in play:
        problems.append(f"the loader is not injected: {play!r}")
    if WIN and f"loader {winpath(loader)}" not in play:
        problems.append(f"the loader is not the install's: {play!r}")

    # What the game reads.
    try:
        load = json.loads((user / "dlc_load.json").read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        load = {}
        problems.append(f"dlc_load.json: {e}")
    if load.get("enabled_mods") != ["mod/ugc_200.mod", "mod/ugc_300.mod"]:
        problems.append(f"enabled_mods: {load.get('enabled_mods')}")
    if load.get("disabled_dlcs") != ["dlc/dlc001_preorder/dlc001.dlc"]:
        problems.append(f"disabled_dlcs: {load.get('disabled_dlcs')}")
    for mod_id, name in (("200", "Alpha Names"), ("300", "\u00c9lan Plus")):
        f = user / "mod" / f"ugc_{mod_id}.mod"
        if not f.exists():
            problems.append(f"{f.name} not written")
            continue
        text = f.read_text(encoding="utf-8")
        folder = winpath(workshop / mod_id).replace("\\", "/") if WIN else (workshop / mod_id).as_posix()
        if text.count("path=") != 1 or f'path="{folder}"' not in text:
            problems.append(f"{f.name}: wrong path:\n{text}")
        if f'remote_file_id="{mod_id}"' not in text or f'name="{name}"' not in text:
            problems.append(f"{f.name}: id or name missing:\n{text}")
        if "C:/Users/Owner" in text:
            problems.append(f"{f.name}: the author's path was kept")
    if (user / "mod" / "ugc_100.mod").exists():
        problems.append("ugc_100.mod written for a mod that is off")
    before = user / "ck3access" / "dlc_load.before.json"
    if not before.exists() or "ugc_100" not in before.read_text(encoding="utf-8"):
        problems.append("the earlier dlc_load.json was not kept")
    try:
        sets = json.loads((user / "ck3access" / "playsets.json").read_text(encoding="utf-8"))
        names = [p["name"] for p in sets["playsets"]]
        if names != ["Default"] or sets["current"] != "Default":
            problems.append(f"playsets.json: {names}, current {sets.get('current')}")
    except (OSError, ValueError, KeyError) as e:
        problems.append(f"playsets.json: {e}")
    if (user / "mod" / "local_one.mod").read_text(encoding="utf-8") != 'name="Beta Local"\npath="mod/local_one"\n':
        problems.append("the local mod's descriptor was changed")

    if problems:
        print("FAIL")
        for p in problems:
            print("  " + p)
        if not VERBOSE:
            print("--- transcript ---\n" + "\n".join(lines[-80:]))
        sys.exit(1)
    print(f"ok: {len(readings)} readings, {len(events)} events, the game's files as expected ({'Windows' if WIN else 'Mac'})")


if __name__ == "__main__":
    main()
