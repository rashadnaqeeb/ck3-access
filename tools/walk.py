"""The regression walk: opens every modelled screen of the main menu in the running game, takes the mod's own
reading of each (`core nav contexts`: every stop, what each row is under, every row as it would be spoken) and
compares it with the reading recorded earlier. A change to shared code that alters an older screen shows up here
as a diff, instead of weeks later as a screen that reads wrong.

  uv run tools/walk.py              walk and compare with the recorded readings; exit status 1 on any difference
  uv run tools/walk.py record       walk and record: the readings become the ones to compare with
  uv run tools/walk.py only NAME... walk only these (main_menu, new_game, settings, ...), comparing
  uv run tools/walk.py --win ...    the same against the game in the Windows VM (tools/ck3.py --win), with readings
                                    of its own
  uv run tools/walk.py ingame [record]
                                    the in-game walk: loads the fixed test save `ck3access_walk` (kept in this
                                    machine's save games; make it again with Save Game if it is lost), reads the
                                    hub, the mod's Ctrl screens and the character window, and exits to the main menu

Needs the game at the main menu and MUTED (it refuses otherwise): it presses keys inside the game. It presses Enter
only on a row whose label it has just read back and that is in its own list below, and it never presses Start,
Continue, a save or a server. The readings hold the game's text and this machine's saves and account, so they live
beside the screenshots in the install folder (CK3ACCESS_DIR/walk), never in the repo."""
import difflib, os, re, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ck3
import replay

FOLDER = os.path.join(ck3.DEST, "walk")
PAUSE = 0.15        # after a key: the game needs a tick or two to act on it
HOME = "main_menu"

# (name, the main menu row that opens it, the screen it must bring up, what to do inside it)
#   tabs: also read every tab of the stop of that name, then go back to the one that was chosen
#   through: a prompt the game may put up first (once a session): read it too, then Escape, which closes only it
#   mask: stops whose rows are not this machine's to predict (other people's servers): only their presence is kept
SCREENS = [
    ("new_game", "New Game", "new_game", {"through": "tutorial_prompt"}),
    ("load_game", "Load", "load_game", {}),
    ("host_game", "Host Game", "host_game", {"tabs": "tabs"}),
    ("join_game", "Join Game", "join_game", {"mask": ["games"]}),
    ("achievements", "Achievements", "achievements", {}),
    ("encyclopedia", "Encyclopedia", "encyclopedia", {}),
    ("credits", "Credits", "credits", {}),
    ("account", "Account", "account", {}),
    ("settings", "Settings", "settings", {"tabs": "tabs"}),
    ("game_rules", "Game Rules", "game_rules", {}),
]


# The in-game walk: the fixed save it loads, and what it reads there: (name, key, the screen it must bring up).
WALK_SAVE = "ck3access_walk"
INGAME = [
    ("game.alerts", "ctrl+a", "mod.alerts"),
    ("game.messages", "ctrl+m", "mod.messages"),
    ("game.resources", "ctrl+r", "mod.resources"),
    ("game.in_progress", "ctrl+w", "mod.in_progress"),
    ("game.character_window", "f1", "character_window"),
    # The character window with the player's memories open as its last stop (its actions stop: Barbershop, then
    # Memories).
    ("game.character_memories", ["f1", "shift+tab", "down", "enter"], "character_window"),
]


class Stop(Exception):
    pass


def current():
    for line in ck3.core("screens").splitlines():
        if line.startswith("current: "):
            return line[len("current: "):].split(";")[0]
    return ""


def rows():
    """The screen as (stop, focused, text) for every row."""
    out, stop = [], ""
    for line in ck3.core("nav").splitlines():
        if line.startswith("-- stop "):
            stop = line[len("-- stop "):]
        elif line[:2] in ("> ", "  "):
            out.append((stop, line.startswith(">"), line[2:]))
    return out


def is_row(text, label):
    return text == label or text.startswith(label + ",")


def press(key):
    if "pushed" not in ck3.core("key", key):
        raise Stop(f"the key {key} was not taken")
    time.sleep(PAUSE)


def wait(what, test, seconds=8):
    deadline = time.time() + seconds
    while time.time() < deadline:
        if test():
            return
        time.sleep(0.2)
    raise Stop(f"gave up waiting for {what}; the mod's current screen is {current()!r}")


def focus(label, stop=None):
    """Moves focus to the row with this label (in this stop, when given) with Tab and the arrows, reading the screen
    back after every key."""
    missing = 0
    for _ in range(160):
        r = rows()
        at = next((i for i, x in enumerate(r) if x[1]), None)
        want = next((i for i, x in enumerate(r) if is_row(x[2], label) and (stop is None or x[0] == stop)), None)
        if want is None:
            # a screen that has just come up may not have all its rows yet (the main menu fades in, and lists its
            # saves again each time): give it a few seconds before calling the row missing
            missing += 1
            if missing > 20:
                raise Stop(f"no row {label!r} on {current()!r}")
            time.sleep(0.5)
            continue
        if at == want:
            return
        if at is None or r[at][0] != r[want][0]:
            press("tab")
        else:
            press("down" if want > at else "up")
    raise Stop(f"could not reach the row {label!r}")


def activate(label, stop=None):
    """Enter on a row, only after reading back that focus is on it."""
    focus(label, stop)
    focused = next((x[2] for x in rows() if x[1]), "")
    if not is_row(focused, label):
        raise Stop(f"focus is on {focused!r}, not on {label!r}: not pressing Enter")
    press("enter")


def reading(mask=()):
    """The screen's reading once it has stood still for two looks."""
    last = None
    for _ in range(12):
        now = ck3.core("nav", "contexts")
        if now == last:
            break
        last = now
        time.sleep(0.4)
    out, hidden = [], False
    for line in last.splitlines():
        if line.startswith("-- stop "):
            hidden = line[len("-- stop "):] in mask
            out.append(line + ("   (rows not recorded: not this machine's to predict)" if hidden else ""))
        elif not hidden:
            out.append(line[2:] if line[:2] == "> " else line.lstrip() if line[:2] == "  " and not line.startswith("   ") else line)
    return "\n".join(out) + "\n"


SNAPPED = []   # the snapshots this walk took, for the fidelity check at its end


def take(name, mask=()):
    """The screen's reading (reading()), and a snapshot of it for tools/replay.py under the same name."""
    text = reading(mask)
    answer = ck3.snapshot(name)
    if not answer.startswith("written"):
        raise Stop(f"no snapshot of {name}: {answer.strip()}")
    SNAPPED.append(name)
    return text


def go_home():
    for _ in range(4):
        if current() == HOME:
            return
        press("escape")
        time.sleep(0.6)
    raise Stop(f"Escape did not lead back to the main menu; the mod's current screen is {current()!r}")


def walk(names):
    found = {}
    if current() != HOME:
        raise Stop(f"the game is not at the main menu (the mod's current screen is {current()!r})")
    for name, label, screen, inside in SCREENS:
        if names and name not in names:
            continue
        activate(label)
        through = inside.get("through")
        wait(f"the screen {screen}", lambda: current() in (screen, through))
        if current() == through:
            found[through] = take(through)
            press("escape")
            wait(f"the screen {screen}", lambda: current() == screen)
        mask = inside.get("mask", ())
        found[name] = take(name, mask)
        tabs = inside.get("tabs")
        if tabs:
            labels = [x[2] for x in rows() if x[0] == tabs]
            chosen = next((t for t in labels if ", selected" in t), labels[0] if labels else None)
            for tab in labels:
                tab_name = tab.split(",")[0]
                activate(tab_name, tabs)
                time.sleep(0.4)
                tab_key = f"{name}.{tab_name.lower().replace(' ', '_')}"
                found[tab_key] = take(tab_key, mask)
            if chosen:
                activate(chosen.split(",")[0], tabs)
                time.sleep(0.3)
        go_home()
        time.sleep(0.3)
    # The main menu is read LAST: visiting the other screens changes it (the game stops suggesting an achievement
    # once the multiplayer screens have been open), and read first it would differ between a first and a second walk.
    if not names or HOME in names:
        found[HOME] = take(HOME)
    return found


def walk_ingame():
    """Loads the fixed save from the main menu, reads the game's screens, and goes back to the main menu. It presses
    Enter only on rows it has just read back: the walk's save, Load, Exit Game, Exit to Main Menu."""
    found = {}
    if current() != HOME:
        raise Stop(f"the game is not at the main menu (the mod's current screen is {current()!r})")
    activate("Load")
    wait("the screen load_game", lambda: current() == "load_game")
    activate(WALK_SAVE)
    time.sleep(0.5)
    activate("Load")
    wait("the game to load (the hub)", lambda: current() == "hub", seconds=240)
    time.sleep(2)   # the HUD fills in its panels over a few frames after the date shows
    found["game.hub"] = take("game.hub")
    for name, keys, screen in INGAME:
        keys = [keys] if isinstance(keys, str) else keys
        for key in keys:
            press(key)
        wait(f"the screen {screen}", lambda: current() == screen)
        found[name] = take(name)
        # Escape until the hub: one press per thing opened (a window over a window takes two), each waited out before
        # the next is pressed, so none goes on to open the in-game menu.
        for _ in range(len(keys) if len(keys) > 1 else 1):
            press("escape")
            try:
                wait("the hub", lambda: current() == "hub", seconds=2)
                break
            except Stop:
                continue
        wait("the hub", lambda: current() == "hub")
    press("escape")
    wait("the in-game menu", lambda: current() == "pause_menu")
    activate("Exit Game")
    wait("the exit dialog", lambda: current() != "pause_menu")
    activate("Exit to Main Menu")
    wait("the main menu", lambda: current() == HOME, seconds=120)
    return found


# The multiplayer checksum is on four screens and changes with every game patch: left out of the comparison (it is
# still in what is recorded), so a patch shows only what it changed in the screens themselves.
CHECKSUM = re.compile(r"(Checksum:? \(?)[0-9a-f]{4}\b")


def steady(text):
    return CHECKSUM.sub(r"\1####", text)


def main():
    global FOLDER, PAUSE
    args = sys.argv[1:]
    if args[:1] == ["--win"]:       # the game in the Windows VM: its own recorded readings, and a slower hand
        ck3.WIN = True
        FOLDER = os.path.join(ck3.DEST, "walk-windows")
        PAUSE = 0.6
        args = args[1:]
    ingame = args[:1] == ["ingame"]
    if ingame:
        args = args[1:]
    record = args[:1] == ["record"]
    names = args[1:] if args[:1] in (["only"], ["record"]) else []
    state = ck3.core("status")
    if "unreachable" in state:
        sys.exit("the game is not running (or its dev server does not answer): `ck3.py status`")
    if "MUTED" not in state:
        sys.exit("THE VOICE IS ON: the walk presses keys in the game and the user would hear all of it. `ck3.py voice off` first.")
    try:
        found = walk_ingame() if ingame else walk(names)
    except Stop as e:
        sys.exit(f"WALK STOPPED: {e}. Nothing was recorded. Look with `ck3.py nav` and `ck3.py shot`.")
    base = os.path.join(FOLDER, "recorded")   # FOLDER is the Windows one after --win
    os.makedirs(base, exist_ok=True)
    # Each screen was also snapshotted: the replay, with this same code, must read each as the game did.
    replay.build()
    unfaithful = replay.fidelity(SNAPPED)
    if record:
        for name, text in found.items():
            with open(os.path.join(base, name + ".txt"), "w") as f:
                f.write(text)
        print(f"recorded {len(found)} readings in {base}: " + ", ".join(found))
        sys.exit(1 if unfaithful else 0)
    differ = 0
    for name, text in found.items():
        path = os.path.join(base, name + ".txt")
        if not os.path.isfile(path):
            print(f"NEW   {name}: no recorded reading (`walk.py record` makes one)")
            differ += 1
            continue
        old = steady(open(path).read())
        text = steady(text)
        if old == text:
            print(f"same  {name}")
            continue
        differ += 1
        print(f"DIFF  {name}")
        for line in list(difflib.unified_diff(old.splitlines(), text.splitlines(), "recorded", "now", lineterm="", n=1))[:60]:
            print("        " + line[:300])
    print(f"{len(found) - differ} of {len(found)} readings are as recorded" + ("" if not differ else f"; {differ} DIFFER"))
    print(f"{len(SNAPPED) - unfaithful} of {len(SNAPPED)} snapshots replay as the game read them")
    sys.exit(1 if differ or unfaithful else 0)


if __name__ == "__main__":
    main()
