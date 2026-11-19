"""The Crusader Kings III install folder, for the dev tools: CK3ACCESS_GAME_DIR, else Steam's own lookup
(steamapps/libraryfolders.vdf -> the library holding appmanifest_1158310.acf -> its installdir), else the default
Steam folder. Stdlib only. Run it to print what it found: `uv run tools/gamepath.py`."""
import json, os, re, sys

APP_ID = "1158310"
MAC = sys.platform == "darwin"

if MAC:
    STEAM_ROOTS = [os.path.expanduser("~/Library/Application Support/Steam")]
else:
    STEAM_ROOTS = [r"C:\Program Files (x86)\Steam"]
    try:
        import winreg
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam") as k:
            STEAM_ROOTS.insert(0, os.path.normpath(winreg.QueryValueEx(k, "SteamPath")[0]))
    except (ImportError, OSError):
        pass


def _steam_lookup():
    for steam in STEAM_ROOTS:
        libs = [steam]
        try:
            with open(os.path.join(steam, "steamapps", "libraryfolders.vdf"), encoding="utf-8", errors="replace") as f:
                libs += [p.replace("\\\\", "\\") for p in re.findall(r'"path"\s+"([^"]*)"', f.read())]
        except OSError:
            pass
        for lib in libs:
            try:
                with open(os.path.join(lib, "steamapps", f"appmanifest_{APP_ID}.acf"), encoding="utf-8", errors="replace") as f:
                    text = f.read()
            except OSError:
                continue
            m = re.search(r'"installdir"\s+"([^"]*)"', text)
            if m:
                d = os.path.join(lib, "steamapps", "common", m.group(1))
                if os.path.isdir(d):
                    return os.path.normpath(d), text
    return None, ""


_found, _manifest = _steam_lookup()
GAME_DIR = os.environ.get("CK3ACCESS_GAME_DIR") or _found or os.path.join(STEAM_ROOTS[-1], "steamapps", "common", "Crusader Kings III")
# The game's own executable: one universal Mach-O (x86_64 + arm64) on the Mac, ck3.exe on Windows.
BINARY = os.path.join(GAME_DIR, "binaries", "ck3.app", "Contents", "MacOS", "ck3") if MAC else os.path.join(GAME_DIR, "binaries", "ck3.exe")
# Saves, settings, logs and the game's own mod folder.
USER_DIR = os.path.expanduser("~/Documents/Paradox Interactive/Crusader Kings III")


def _read(*parts):
    try:
        with open(os.path.join(GAME_DIR, *parts), encoding="utf-8", errors="replace") as f:
            return f.read().strip()
    except OSError:
        return ""


def build_info():
    """What identifies this game build: the version the launcher shows, Steam's build id, and the source revisions
    Paradox ships beside the binaries (the same revisions build every platform)."""
    try:
        version = json.loads(_read("launcher", "launcher-settings.json"))["version"]
    except (ValueError, KeyError):
        version = ""
    m = re.search(r'"buildid"\s+"(\d+)"', _manifest)
    return {
        "version": version,
        "steam_buildid": m.group(1) if m else "",
        "titus_branch": _read("titus_branch.txt"),
        "titus_rev": _read("titus_rev.txt"),
        "clausewitz_branch": _read("clausewitz_branch.txt"),
        "clausewitz_rev": _read("clausewitz_rev.txt"),
        "checksum": _read("binaries", "checksum.txt"),
    }


def keep():
    """Clones the game's program file to build/mac-builds/<steam build>/ck3 unless it is there already. Steam
    replaces the file the moment a patch arrives, and the patch can then only be understood by comparing: on
    2026-11-19 the old file was gone before anyone looked. A clone (`cp -c`) costs no disk until that day."""
    import subprocess
    build = build_info()["steam_buildid"]
    if not build or not os.path.isfile(BINARY):
        return "not kept: the game's program file or Steam's build number was not found"
    folder = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "mac-builds", build)
    copy = os.path.join(folder, "ck3")
    if os.path.isfile(copy):
        same = os.path.getsize(copy) == os.path.getsize(BINARY)
        return f"kept already: Steam build {build}" + ("" if same else " (BUT ITS SIZE DIFFERS from the installed file: Steam's build number and the file disagree, look)")
    os.makedirs(folder, exist_ok=True)
    subprocess.check_call(["cp", "-c", BINARY, copy])
    return f"kept: Steam build {build} cloned to {copy}"


if __name__ == "__main__":
    if sys.argv[1:] == ["keep"]:
        print(keep())
        sys.exit(0)
    print("game dir:", GAME_DIR)
    print("binary:  ", BINARY, "" if os.path.isfile(BINARY) else "(MISSING)")
    print("user dir:", USER_DIR, "" if os.path.isdir(USER_DIR) else "(not created yet: the game has never run here)")
    for k, v in build_info().items():
        print(f"{k}: {v}")
