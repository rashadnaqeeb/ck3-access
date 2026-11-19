"""Switches every DLC of the game off, or back on, for a test of how the mod reads the game a player without DLC has.

  uv run tools/dlc.py off      writes dlc_load.json in the game's user folder with every DLC listed as disabled
  uv run tools/dlc.py mods ID...   every DLC on, and these Steam Workshop mods loaded, in this order (a mod's ID
                               is its folder's name under steamapps/workshop/content/1158310)
  uv run tools/dlc.py on       removes that file again (and the mod descriptors `mods` wrote): the plain game
  uv run tools/dlc.py          says which it is

A player picks mods and their order in Paradox's launcher, which writes the same two things `mods` does: a
descriptor per mod in the user folder's mod/ (the mod's own descriptor.mod plus where it is on disk), and their
names under "enabled_mods" in dlc_load.json. The dev launch goes past the launcher, so this stands in for it.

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
        return f"written by this tool: dlc_load.json disables {len(data.get('disabled_dlcs', []))} DLCs and enables {len(data.get('enabled_mods', []))} mod(s) {data.get('enabled_mods', [])}"
    return f"a dlc_load.json that is not this tool's: {len(data.get('disabled_dlcs', []))} DLCs disabled, {len(data.get('enabled_mods', []))} mods enabled"


def workshop():
    return os.path.normpath(os.path.join(gamepath.GAME_DIR, "..", "..", "workshop", "content", "1158310"))


def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else ""
    if cmd not in ("on", "off", "mods"):
        return print(state())
    if os.path.isfile(PATH) and not ours():
        sys.exit(f"{PATH} exists and was not written by this tool: left alone. {state()}")
    if cmd == "on":
        if os.path.isfile(PATH):
            os.remove(PATH)
        if ours():
            for made in open(NOTE).read().split("\n"):      # the mod descriptors this tool wrote, and its folder
                if made and os.path.isfile(made):
                    os.remove(made)
            mod_dir = os.path.join(gamepath.USER_DIR, "mod")
            if os.path.isdir(mod_dir) and not os.listdir(mod_dir):
                os.rmdir(mod_dir)
            os.remove(NOTE)
        return print(state())
    if cmd == "mods":
        ids = sys.argv[2:]
        if not ids:
            sys.exit("mods needs at least one Workshop ID")
        mod_dir = os.path.join(gamepath.USER_DIR, "mod")
        made, enabled = [], []
        for mod_id in ids:
            folder = os.path.join(workshop(), mod_id)
            descriptor = os.path.join(folder, "descriptor.mod")
            if not os.path.isfile(descriptor):
                sys.exit(f"no Workshop mod {mod_id} at {folder}")
            target = os.path.join(mod_dir, f"ugc_{mod_id}.mod")
            if os.path.exists(target):
                sys.exit(f"{target} exists already (the launcher's?): left alone, nothing written")
            made.append((target, open(descriptor).read().rstrip("\n") + f'\npath="{folder}"\n'))
            enabled.append(f"mod/ugc_{mod_id}.mod")
        os.makedirs(mod_dir, exist_ok=True)
        for target, text in made:
            open(target, "w").write(text)
        with open(PATH, "w") as f:
            json.dump({"enabled_mods": enabled, "disabled_dlcs": []}, f)
        os.makedirs(os.path.dirname(NOTE), exist_ok=True)
        open(NOTE, "w").write("\n".join(t for t, _ in made))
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
