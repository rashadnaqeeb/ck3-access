"""Switches every DLC of the game off, or back on, for a test of how the mod reads the game a player without DLC has.

  uv run tools/dlc.py off      writes dlc_load.json in the game's user folder with every DLC listed as disabled
  uv run tools/dlc.py on       removes that file again
  uv run tools/dlc.py          says which it is

The game reads the file when it starts (Paradox's launcher writes the same file from its playsets), so: `off`, start
the game, `walk.py` (the differences are the test: content may go, but every screen must still be read by its own
model, and none may be given back to the fallback), quit, `on`, and a last walk to see everything back. The saves
on the main menu then say "Missing DLC" and Continue is disabled: expected. The file is only ever this tool's: it
refuses to touch one it did not write (a player's own, from the launcher, lists mods)."""
import glob, json, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gamepath

PATH = os.path.join(gamepath.USER_DIR, "dlc_load.json")
# What says the file is this tool's: a note beside the mod's own files, never a word inside the game's file (the
# file that was tested in the game on 2026-11-19 had the game's two keys and nothing else).
NOTE = os.path.join(os.path.expanduser("~/Library/Application Support/CK3Access/dev"), "dlc_off_by_tool")


def ours():
    return os.path.isfile(NOTE)


def state():
    if not os.path.isfile(PATH):
        return "on: there is no dlc_load.json (the game loads every DLC it finds and no mods)"
    data = json.load(open(PATH))
    if ours():
        return f"OFF: dlc_load.json disables {len(data.get('disabled_dlcs', []))} DLCs (written by this tool)"
    return f"a dlc_load.json that is not this tool's: {len(data.get('disabled_dlcs', []))} DLCs disabled, {len(data.get('enabled_mods', []))} mods enabled"


def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else ""
    if cmd not in ("on", "off"):
        return print(state())
    if os.path.isfile(PATH) and not ours():
        sys.exit(f"{PATH} exists and was not written by this tool: left alone. {state()}")
    if cmd == "on":
        if os.path.isfile(PATH):
            os.remove(PATH)
        if ours():
            os.remove(NOTE)
        return print(state())
    game = os.path.join(gamepath.GAME_DIR, "game")
    dlcs = sorted(os.path.relpath(p, game) for p in glob.glob(os.path.join(game, "dlc", "*", "*.dlc")))
    if not dlcs:
        sys.exit(f"no DLC descriptors under {game}/dlc")
    with open(PATH, "w") as f:
        json.dump({"enabled_mods": [], "disabled_dlcs": dlcs}, f)
    os.makedirs(os.path.dirname(NOTE), exist_ok=True)
    open(NOTE, "w").close()
    print(state())


if __name__ == "__main__":
    main()
