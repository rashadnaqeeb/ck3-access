"""Dev-loop client for the Mac. Talks to the loader's loopback server inside the game (src/mac/loader.cpp);
never touches focus or real input. One place for what was a pile of curl, pgrep and sleep.

  uv run tools/ck3.py launch [--no-build] [-- game options]   build, start unfocused and muted, wait until widgets exist
  uv run tools/ck3.py play              build and start the game FOR THE USER: in front, with sound, the mod speaking
  uv run tools/ck3.py status            not running / starting / loading or stalled / running / CRASHED, in one line
  uv run tools/ck3.py health            the loader's own report
  uv run tools/ck3.py build             build the core, the locale files and the probes (the loader too when the game is down)
  uv run tools/ck3.py reload            build, then put the new core into the running game; prints what it said on start
  uv run tools/ck3.py core [CMD] [ARG]  a command to the core: status (default), say TEXT, spoken [SINCE], silence
  uv run tools/ck3.py spoken [SINCE]    what the mod has said, each line with its index (! = interrupting)
  uv run tools/ck3.py key NAME...       press keys inside the game one by one (up, down, enter, shift+tab, ctrl+down, a...)
                                        and print what the mod said after each: the way a change is driven and checked
  uv run tools/ck3.py probe NAME [ARG] [--here]     run a probe (on the game's main thread unless --here)
  uv run tools/ck3.py tree [all|info]   the visible widget tree (all: hidden too; info: with the game's GetWidgetInfo)
  uv run tools/ck3.py tip               tooltips of the visible buttons
  uv run tools/ck3.py click TARGET [--full]   name | name@ancestor | text=Label[@ancestor]; --full = press and release events
  uv run tools/ck3.py say TEXT          speak through the core's speech (debug only; the user hears it, muted or not)
  uv run tools/ck3.py voice on|off      a dev run is MUTED: lines are recorded for `spoken`, not spoken. `voice on` lets
                                        the user hear the mod; turn it off again before driving the game
  uv run tools/ck3.py quit              the game's own Exit to Desktop button; kill if that fails
  uv run tools/ck3.py kill              force-quit (the game ignores a polite signal)
  uv run tools/ck3.py log [N]           the last N lines of the loader's log and of the game's log
  uv run tools/ck3.py front             which app is in front (to check a launch did not take the keyboard)

A dev call that times out is followed by `status` before anything is relaunched: a crashed game can look alive.
Ask the user before launching unless they have handed the game over for the current stretch of work."""
import argparse, glob, os, subprocess, sys, time, urllib.parse, urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCRIPTS = os.path.join(ROOT, "tools", "mac")
DEST = os.environ.get("CK3ACCESS_DIR") or os.path.expanduser("~/Library/Application Support/CK3Access/dev")
USER = os.path.expanduser("~/Documents/Paradox Interactive/Crusader Kings III")
PORT = 8772


def get(path, timeout=100):
    try:
        with urllib.request.urlopen(f"http://127.0.0.1:{PORT}{path}", timeout=timeout) as r:
            return r.read().decode("utf-8", errors="replace")
    except OSError:
        return None


def probe(name, arg="", here=False, timeout=100):
    q = {"name": name}
    if arg: q["arg"] = arg
    if here: q["thread"] = "here"
    out = get("/probe?" + urllib.parse.urlencode(q), timeout)
    if out is None:
        sys.exit("dev server unreachable; run `ck3.py status`")
    return out


def pids(pattern, exact=True):
    r = subprocess.run(["pgrep", "-x" if exact else "-f", pattern], capture_output=True, text=True)
    return [int(p) for p in r.stdout.split()]


def front():
    asn = subprocess.run(["lsappinfo", "front"], capture_output=True, text=True).stdout.strip()
    out = subprocess.run(["lsappinfo", "info", "-only", "name", asn], capture_output=True, text=True).stdout
    return out.split('"')[1] if '"' in out else out.strip()


def status():
    game = pids("ck3")
    reporter = pids("crash_reporter/binaries/CrashReporter", exact=False)
    crashes = sorted(glob.glob(os.path.join(USER, "crashes", "*")), key=os.path.getmtime)
    last = f"; newest crash folder: {os.path.basename(crashes[-1])}" if crashes else ""
    if reporter:
        return f"CRASHED: the game's crash reporter is up (pid {reporter[0]}){last}"
    if not game:
        return "not running" + last
    if get("/health", 3) is None:
        return f"starting or not injected: pid {game[0]}, the loader's server does not answer"
    out = get("/probe?name=tree", 30)
    if out is None or "TIMEOUT" in out or "HUNG" in out:
        return f"loading or stalled: pid {game[0]}, the main thread is not running jobs"
    tail = out.strip().splitlines()[-1] if out.strip() else ""
    return f"running: pid {game[0]}, {tail.strip('- ')}"


def launch(a):
    if pids("ck3"):
        sys.exit("the game is already running: " + status())
    before = front()
    if not a.no_build:
        subprocess.check_call([os.path.join(SCRIPTS, "build.sh")])
    subprocess.check_call([os.path.join(SCRIPTS, "run.sh")] + a.options)
    deadline = time.time() + 240
    while time.time() < deadline:
        time.sleep(3)
        if not pids("ck3"):
            sys.exit("the game exited during start-up: " + status())
        out = get("/probe?name=tree", 15)
        if out and "widgets printed" in out and int(out.strip().splitlines()[-1].split()[1]) > 50:
            break
    print(status())
    print(f"front app before: {before}; now: {front()}")


def core(cmd="", arg="", timeout=100):
    q = {"cmd": cmd}
    if arg:
        q["arg"] = arg
    out = get("/core?" + urllib.parse.urlencode(q), timeout)
    return out if out is not None else "dev server unreachable; run `ck3.py status`\n"


def reload_core():
    subprocess.check_call([os.path.join(SCRIPTS, "build.sh")])
    if not pids("ck3"):
        return print("built; the game is not running")
    print(get("/reload", 100) or "dev server unreachable; run `ck3.py status`\n", end="")
    time.sleep(0.5)
    print(core("status"), end="")
    print(core("spoken"), end="")


def press(names):
    """Presses keys one by one inside the game (never on the desktop) and prints what the mod said after each."""
    cursor = core("spoken", "999999999").split()[1]
    for name in names:
        out = core("key", name)
        if "pushed" not in out:
            print(f"{name}: {out.strip()}")
            continue
        time.sleep(0.35)
        lines = core("spoken", cursor).splitlines()
        cursor = lines[0].split()[1]
        said = [l.split(": ", 1)[1] for l in lines[1:]]
        print(f"{name}: " + (" | ".join(said) if said else "(silence)"))


def quit_game():
    if not pids("ck3"):
        return print("not running")
    get("/probe?" + urllib.parse.urlencode({"name": "click", "arg": "exit_game_button"}), 30)
    for _ in range(10):
        time.sleep(1)
        if not pids("ck3"):
            return print("quit through Exit to Desktop")
    kill()


def kill():
    subprocess.run(["pkill", "-9", "-x", "ck3"])
    time.sleep(1)
    print("killed" if not pids("ck3") else "still running")


def tail(path, n):
    try:
        with open(path, errors="replace") as f:
            return "".join(f.readlines()[-n:])
    except OSError:
        return f"(no {path})\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("launch"); s.add_argument("--no-build", action="store_true"); s.add_argument("options", nargs="*")
    for name in ("status", "health", "tip", "quit", "kill", "front", "build", "reload", "play"):
        sub.add_parser(name)
    s = sub.add_parser("probe"); s.add_argument("name"); s.add_argument("arg", nargs="?", default=""); s.add_argument("--here", action="store_true")
    s = sub.add_parser("tree"); s.add_argument("mode", nargs="?", default="")
    s = sub.add_parser("click"); s.add_argument("target"); s.add_argument("--full", action="store_true")
    s = sub.add_parser("say"); s.add_argument("text")
    s = sub.add_parser("core"); s.add_argument("command", nargs="?", default=""); s.add_argument("arg", nargs="?", default="")
    s = sub.add_parser("spoken"); s.add_argument("since", nargs="?", default="")
    s = sub.add_parser("key"); s.add_argument("keys", nargs="+")
    s = sub.add_parser("voice"); s.add_argument("state", choices=["on", "off"])
    s = sub.add_parser("log"); s.add_argument("n", nargs="?", type=int, default=20)
    a = ap.parse_args()
    if a.cmd == "launch": launch(a)
    elif a.cmd == "status": print(status())
    elif a.cmd == "play":
        if pids("ck3"):
            sys.exit("the game is already running: " + status())
        subprocess.check_call([os.path.join(SCRIPTS, "build.sh")])
        subprocess.check_call([os.path.join(SCRIPTS, "run.sh"), "--play"])
    elif a.cmd == "build": subprocess.check_call([os.path.join(SCRIPTS, "build.sh")])
    elif a.cmd == "reload": reload_core()
    elif a.cmd == "core": print(core(a.command, a.arg), end="")
    elif a.cmd == "spoken": print(core("spoken", a.since), end="")
    elif a.cmd == "key": press(a.keys)
    elif a.cmd == "voice": print(core("voice", a.state), end="")
    elif a.cmd == "health": print(get("/health", 5) or "dev server unreachable; run `ck3.py status`", end="")
    elif a.cmd == "probe": print(probe(a.name, a.arg, a.here), end="")
    elif a.cmd == "tree": print(probe("tree", a.mode), end="")
    elif a.cmd == "tip": print(probe("tip"), end="")
    elif a.cmd == "click": print(probe("click", ("full:" if a.full else "") + a.target), end="")
    elif a.cmd == "say": print(core("say", a.text), end="")
    elif a.cmd == "quit": quit_game()
    elif a.cmd == "kill": kill()
    elif a.cmd == "front": print(front())
    elif a.cmd == "log":
        print("== loader.log\n" + tail(os.path.join(DEST, "loader.log"), a.n) + "== game.log\n" + tail(os.path.join(USER, "logs", "game.log"), a.n), end="")


if __name__ == "__main__":
    main()
