"""Dev-loop client for the Mac. Talks to the loader's loopback server inside the game (src/mac/loader.cpp);
never touches focus or real input. One place for what was a pile of curl, pgrep and sleep.

  uv run tools/ck3.py launch [--no-build] [-- game options]   build, start unfocused and muted, wait until widgets exist
  uv run tools/ck3.py play              build and start the game FOR THE USER: in front, with sound, the mod speaking
  uv run tools/ck3.py status            not running / starting / loading or stalled / running / CRASHED, in one line
  uv run tools/ck3.py health            the loader's own report
  uv run tools/ck3.py build             build the core, the locale files and the probes (the loader too when the game is down)
  uv run tools/ck3.py reload            build, then put the new core into the running game; prints what it said on start
  uv run tools/ck3.py core [CMD] [ARG]  a command to the core: status (default), say TEXT, spoken [SINCE], paused, silence
  uv run tools/ck3.py spoken [SINCE]    what the mod has said, each line with its index (! = interrupting)
  uv run tools/ck3.py snapshot NAME     the game's interface as it is, with the game's answers, into the install
                                        folder's snapshots/NAME.json, for tools/replay.py
  uv run tools/ck3.py nav [all]         the screen as the mod has it, cut to what matters: every stop with its size, the
                                        rows around the focused one (>), the first rows of the others. `all`: everything
  uv run tools/ck3.py type TEXT         type text inside the game (type-ahead, or a text field being edited)
  uv run tools/ck3.py key NAME...       press keys inside the game one by one (up, down, enter, shift+tab, ctrl+down, a...)
                                        and print what the mod said after each: the way a change is driven and checked
  uv run tools/ck3.py probe NAME [ARG] [--here]     run a probe (on the game's main thread unless --here)
  uv run tools/ck3.py tree [all|info] [--under NAME] [--brief]
                                        the visible widget tree (all: hidden too; info: with the game's GetWidgetInfo);
                                        --under: only the widget of that name and what is in it; --brief: only widgets
                                        with a name, a text or a tooltip (their depth kept)
  uv run tools/ck3.py shot [NAME]       a picture of what the game is drawing, made by the game itself (no focus, no
                                        macOS permission); prints the file's path, scaled down to 1600 pixels wide
  uv run tools/ck3.py tip               tooltips of the visible buttons
  uv run tools/ck3.py click TARGET [--full]   name | name@ancestor | text=Label[@ancestor]; --full = press and release events
  uv run tools/ck3.py say TEXT          speak through the core's speech (debug only; the user hears it, muted or not)
  uv run tools/ck3.py voice on|off      a dev run is MUTED: lines are recorded for `spoken`, not spoken. `voice on` lets
                                        the user hear the mod; turn it off again before driving the game
  uv run tools/ck3.py quit              the game's own Exit to Desktop button; kill if that fails
  uv run tools/ck3.py kill              force-quit (the game ignores a polite signal)
  uv run tools/ck3.py log [N]           the last N lines of the loader's log and of the game's log
  uv run tools/ck3.py front             which app is in front (to check a launch did not take the keyboard)

`uv run tools/ck3.py --win <command>` talks to the game in the "Windows 11" VM instead (launch, status, reload, core,
spoken, nav, key, type, probe, kill, log, health): the same server, asked from inside the VM through prlctl. Only
when the user has asked for the VM. Mute the VM's sound first (`vmps tools/win/volume.ps1 mute`). The Windows game has
a user folder of its own on the VM's disk (tools/win/run.ps1), and it runs beside the Mac's only with the VM offline:
  uv run tools/ck3.py --win offline     the VM's network card cut and its Steam set to start offline (one Steam account
                                        plays on one machine at a time); `launch` refuses while the VM is online
  uv run tools/ck3.py --win online      both back, for Steam to patch the game: only while no CK3 runs on either machine

A dev call that times out is followed by `status` before anything is relaunched: a crashed game can look alive.
Ask the user before launching unless they have handed the game over for the current stretch of work."""
import argparse, glob, os, subprocess, sys, time, urllib.parse, urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCRIPTS = os.path.join(ROOT, "tools", "mac")
DEST = os.environ.get("CK3ACCESS_DIR") or os.path.expanduser("~/Library/Application Support/CK3Access/dev")
USER = os.path.expanduser("~/Documents/Paradox Interactive/Crusader Kings III")
PORT = 8772


_request = 0
WIN = False     # `ck3.py --win ...`: the game in the "Windows 11" VM, reached through prlctl
VM = "Windows 11"
WIN_USER = r"%LOCALAPPDATA%\CK3Access\userdir"    # the Windows game's user folder, on the VM's disk (run.ps1)


def vm(*command, timeout=120):
    """Runs a program inside the VM as the logged-in user and returns what it printed (None when it could not run)."""
    try:
        r = subprocess.run(["prlctl", "exec", VM, "--current-user", *command], capture_output=True, timeout=timeout)
    except (OSError, subprocess.TimeoutExpired):
        return None
    return r.stdout.decode("utf-8", errors="replace").replace("\r\n", "\n") if r.returncode == 0 else None


def get(path, timeout=100):
    if WIN:
        # The loader's server listens on the VM's own loopback: ask from inside. prlctl loses an answer now and
        # then ("PrlJob_GetResult: Invalid argument") after the request has gone out, so every request carries an
        # id and is asked again with the same one: the server answers a repeated id from memory and runs nothing
        # twice.
        global _request
        _request += 1
        url = f"http://127.0.0.1:{PORT}{path}{'&' if '?' in path else '?'}id={os.getpid()}-{_request}"
        for _ in range(4):
            out = vm("curl", "-s", "-m", str(timeout), "-H", "X-CK3Access: dev", url, timeout=timeout + 15)
            if out is not None:
                return out
            time.sleep(0.3)
        return None
    try:
        # The header: the loader's server answers no request without it (src/mac/loader.cpp says why).
        request = urllib.request.Request(f"http://127.0.0.1:{PORT}{path}", headers={"X-CK3Access": "dev"})
        with urllib.request.urlopen(request, timeout=timeout) as r:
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


def win_status():
    tasks = vm("tasklist")
    if tasks is None:       # prlctl does not always answer the first time
        time.sleep(1)
        tasks = vm("tasklist")
    if tasks is None:
        return "unknown: the VM did not answer (is it running? `prlctl status \"Windows 11\"`)"
    if "CrashReporter.exe" in tasks:
        return "CRASHED: the game's crash reporter is up in the VM"
    if "ck3.exe" not in tasks:
        return "not running (in the VM)"
    health = get("/health", 5)
    if health is None or "ticks" not in health:
        return "starting or the loader is not in it: ck3.exe runs in the VM, the loader's server does not answer"
    return "running in the VM: " + ", ".join(l for l in health.splitlines() if l.startswith(("pid", "ticks")))


def win_scripts(name, *args, again=False):
    """A PowerShell script of tools/win, run in the VM from the repo's folder; its output. With `again`, asked again
    when Parallels lost the answer ("PrlJob_GetResult"): only for a script that can safely run twice."""
    for _ in range(3 if again else 1):
        r = subprocess.run(["vmps", os.path.join("tools", "win", name), *args], capture_output=True, text=True, cwd=ROOT)
        out = "\n".join(l for l in (r.stdout + r.stderr).splitlines() if not l.startswith("vmrun:"))
        if "PrlJob_GetResult" not in out:
            break
        time.sleep(1)
    return r.returncode, out


def status():
    if WIN:
        return win_status()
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


def win_network():
    """'connected' or 'disconnected': the VM's one network card (net0), as Parallels has it."""
    out = subprocess.run(["prlctl", "list", "-i", VM], capture_output=True, text=True).stdout
    line = next((l for l in out.splitlines() if l.strip().startswith("net0")), "")
    return "disconnected" if "state=disconnected" in line else "connected"


def win_online(online):
    """`--win offline`: the network card cut first, then Steam restarted offline (a Steam started online with the
    network up would sign in). `--win online`: the card back first, so the restarted Steam can sign in and patch."""
    if "ck3.exe" in (vm("tasklist") or ""):
        sys.exit("the game is running in the VM: quit it first")
    if online:
        subprocess.run(["prlctl", "set", VM, "--device-set", "net0", "--connect"], capture_output=True)
        print(win_scripts("steam.ps1", "online")[1])
        print("the VM is ONLINE: start no CK3 in it while the Mac plays; `ck3.py --win offline` when Steam has updated")
    else:
        subprocess.run(["prlctl", "set", VM, "--device-set", "net0", "--disconnect"], capture_output=True)
        print(win_scripts("steam.ps1", "offline")[1])
    print(f"network {win_network()}; Steam {win_scripts('steam.ps1', again=True)[1]}")


def win_launch():
    if "ck3.exe" in (vm("tasklist") or ""):
        sys.exit("the game is already running: " + status())
    # One Steam account plays on one machine at a time: an online VM game can log the Mac's Steam off (2026-11-18).
    steam = win_scripts("steam.ps1", again=True)[1]
    if (win_network() != "disconnected" or not steam.startswith("offline")) and not os.environ.get("CK3ACCESS_WIN_ONLINE"):
        sys.exit(f"the VM is online (network {win_network()}; Steam {steam}): `ck3.py --win offline` first, or "
                 "CK3ACCESS_WIN_ONLINE=1 when no game runs on the Mac")
    if "not running" in steam:
        sys.exit("Steam is not running in the VM: `ck3.py --win offline` starts it")
    rc, out = win_scripts("build.ps1")
    print(out)
    if rc != 0:
        sys.exit("BUILD FAILED in the VM")
    # CK3ACCESS_ANY_BUILD on the Mac is passed on: research on a build not yet verified (game-patch skill)
    print(win_scripts("run.ps1", *(["-AnyBuild"] if os.environ.get("CK3ACCESS_ANY_BUILD") else []))[1])
    deadline = time.time() + 300
    while time.time() < deadline:
        time.sleep(5)
        state = status()
        if state.startswith(("CRASHED", "not running")):
            sys.exit(state)
        if "ticks" in state and int(state.rsplit("ticks ", 1)[1]) > 600:
            break
    print(status())


def launch(a):
    if WIN:
        return win_launch()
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


def build(quiet=False):
    """Runs the build. On failure prints the compiler's errors and stops, in words a filter cannot hide."""
    if WIN:
        rc, out = win_scripts("build.ps1")
        if rc != 0:
            print(out)
            sys.exit("BUILD FAILED: nothing was reloaded, the game still runs the previous core")
        if not quiet:
            print(out)
        return
    p = subprocess.run([os.path.join(SCRIPTS, "build.sh")], capture_output=True, text=True)
    out = p.stdout + p.stderr
    if p.returncode != 0:
        errors = [l for l in out.splitlines() if "error" in l.lower()]
        print("\n".join(errors[:30] or out.splitlines()[-30:]))
        sys.exit("BUILD FAILED: nothing was reloaded, the game still runs the previous core")
    if not quiet:
        print(out, end="")


def build_warnings():
    """The game can be patched under us (Steam does it unasked, overnight). Says so when the program file is no longer
    the one the symbol dump and the disassembly were made from: every address in them is then wrong."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import gamepath, sym
    out = []
    now = sym.stamp() if os.path.isfile(gamepath.BINARY) else None
    for label, path, key in (("symbol dump", sym.paths("arm64")["info"], "stamp: "),
                             ("disassembly dump", os.path.join(ROOT, "build", "disasm", "arm64", "info.txt"), "binary ")):
        if not os.path.isfile(path):
            continue
        made = next((l[len(key):].strip() for l in open(path) if l.startswith(key)), None)
        if now and made and made != now:
            out.append(f"WARNING: THE GAME'S PROGRAM FILE CHANGED since the {label} was made (a game patch?). "
                       "Rerun `sym.py dump` and `disasm_all.py`, then `bindings.py`; see src/game/build.h.")
    return out


def reload_core():
    build(quiet=True)
    for w in ([] if WIN else build_warnings()):
        print(w)
    if not WIN and not pids("ck3"):
        return print("built; the game is not running")
    print(get("/reload", 100) or "dev server unreachable; run `ck3.py status`\n", end="")
    time.sleep(0.5)
    state = core("status")
    print(state, end="")
    print(core("spoken"), end="")
    if "MUTED" not in state and "unreachable" not in state:
        print("WARNING: THE VOICE IS ON. The user hears everything the mod says. `ck3.py voice off` unless they asked to listen.")


def shot(name):
    """Has the game save its own frame, waits for the file, moves it out of the game's folder, scales it down and
    prints its path. The game writes through its own file layer, which only takes a path inside its user folder."""
    import shutil
    folder = os.path.join(DEST, "shots")
    os.makedirs(folder, exist_ok=True)
    final = os.path.join(folder, (name or time.strftime("shot-%H%M%S")) + ".png")
    relative = "screenshots/ck3access-shot.png"
    if WIN:
        return win_shot(relative, final)
    made = os.path.join(USER, relative)
    had_folder = os.path.isdir(os.path.dirname(made))
    os.makedirs(os.path.dirname(made), exist_ok=True)
    if os.path.exists(made):
        os.remove(made)
    out = core("shot", relative)
    if "queued" not in out:
        sys.exit(out.strip())
    for _ in range(100):   # the render thread writes it a frame or two later: wait for the PNG's last chunk
        time.sleep(0.1)
        if os.path.exists(made) and os.path.getsize(made) > 12:
            with open(made, "rb") as f:
                f.seek(-12, os.SEEK_END)
                if f.read(12)[4:8] == b"IEND":
                    break
    else:
        sys.exit("no complete picture appeared; see the game's logs/error.log (`ck3.py log`)")
    shutil.move(made, final)
    if not had_folder and not os.listdir(os.path.dirname(made)):
        os.rmdir(os.path.dirname(made))   # leave the user's game folder as it was
    subprocess.run(["sips", "-Z", "1600", final], capture_output=True)
    print(final)


def win_shot(relative, final):
    """shot() for the Windows game, whose user folder is on the VM's disk: the picture is waited for there and copied
    out through the folder the VM shares with the Mac."""
    made = WIN_USER + "\\" + relative.replace("/", "\\")
    vm("cmd", "/c", "del", "/q", made)
    out = core("shot", relative)
    if "queued" not in out:
        sys.exit(out.strip())
    size = None
    for _ in range(40):     # the render thread writes it a frame or two later: wait until its size holds
        time.sleep(0.5)
        listing = vm("cmd", "/c", "for", "%f", "in", f'("{made}")', "do", "@echo", "%~zf") or ""
        now = listing.strip()
        if now.isdigit() and int(now) > 12 and now == size:
            break
        size = now
    else:
        sys.exit("no complete picture appeared; see the game's logs/error.log (`ck3.py --win log`)")
    home = os.path.expanduser("~")
    target = "\\\\Mac\\Home\\" + os.path.relpath(final, home).replace("/", "\\")
    vm("cmd", "/c", "move", "/y", made, target)
    if not os.path.exists(final):
        sys.exit(f"the picture could not be copied out of the VM ({made})")
    subprocess.run(["sips", "-Z", "1600", final], capture_output=True)
    print(final)


def nav(everything):
    """`core nav`, shortened: a long list is cut to the rows around focus, a long row to 220 characters."""
    text = core("nav")
    if everything:
        return print(text, end="")
    stops, current = [], None
    for line in text.splitlines():
        if line.startswith("-- stop "):
            current = [line, []]
            stops.append(current)
        elif current is not None:
            current[1].append(line)
        else:
            print(line)
    for header, rows in stops:
        focus = next((i for i, r in enumerate(rows) if r.startswith(">")), None)
        print(f"{header[:100]}  ({len(rows)} row{'s' if len(rows) != 1 else ''})")
        if focus is None:
            shown = range(0, min(3, len(rows)))
        else:
            shown = range(max(0, focus - 4), min(len(rows), focus + 5))
        if shown and shown[0] > 0:
            print(f"    ... {shown[0]} above")
        for i in shown:
            print(rows[i][:220] + (" ..." if len(rows[i]) > 220 else ""))
        if shown and shown[-1] < len(rows) - 1:
            print(f"    ... {len(rows) - 1 - shown[-1]} below")


def tree(mode, under, brief):
    """The tree probe's output, optionally only one widget's part of it and only the lines that say something."""
    lines = probe("tree", mode).splitlines()
    if under:
        start = next((i for i, l in enumerate(lines) if f"'{under}'" in l), None)
        if start is None:
            sys.exit(f"no visible widget named {under!r}")
        depth = len(lines[start]) - len(lines[start].lstrip())
        end = start + 1
        while end < len(lines) and (len(lines[end]) - len(lines[end].lstrip()) > depth) and not lines[end].startswith("--"):
            end += 1
        lines = lines[start:end]
    if brief:
        lines = [l for l in lines if "'" in l or '="' in l or l.startswith("--")]
    print("\n".join(lines))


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


def win_quit():
    """Exit to Desktop in the Windows game, and HOW it ended. A process that is gone has not thereby exited cleanly:
    on 2026-11-19 the game died of heap corruption at exit and only Windows' event log knew. So a script in the VM
    takes hold of the process first (tools/win/ended.ps1), and its exit code and the event log are the answer."""
    # Through win_status, which asks again and says "unknown" when the VM does not answer: a lost answer read as
    # "not running" (2026-11-19) sent a second Exit, and the game was found hung in that run.
    state = win_status()
    if not state.startswith("running"):
        return print(state)
    watcher = subprocess.Popen(["vmps", os.path.join("tools", "win", "ended.ps1")], cwd=ROOT, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True)
    time.sleep(6)       # the script has to be holding the process before it ends
    said = core("click", "exit_game_button")
    print(said, end="")
    if not said.startswith("clicked"):
        watcher.kill()
        return print("NOT QUIT: the Exit to Desktop button is on the main menu only. Go there, or `ck3.py --win kill`.")
    out, _ = watcher.communicate(timeout=150)
    print("\n".join(l for l in out.splitlines() if not l.startswith("vmrun:")))
    if "exit code 0 " not in out:
        print("THE GAME DID NOT EXIT CLEANLY. That is a bug to look at, not a slow quit (docs/devlog.md, 2026-11-19).")


def quit_game():
    if WIN:
        return win_quit()
    if not pids("ck3"):
        return print("not running")
    get("/probe?" + urllib.parse.urlencode({"name": "click", "arg": "exit_game_button"}), 30)
    for _ in range(15):
        time.sleep(1)
        if not pids("ck3"):
            return print("quit through Exit to Desktop")
    # A game that does not end after Exit to Desktop is a BUG, not a slow quit: on 2026-11-18 it was the game
    # hanging in its own crash handler during exit (docs/devlog.md). Look before the evidence is killed.
    print("THE GAME DID NOT EXIT 15 s AFTER Exit to Desktop. That is a bug: `sample ck3 2` shows where it hangs.")
    print("Sampling it, then force-quitting.")
    out = os.path.join(DEST, "quit_hang_sample.txt")
    subprocess.run(["sample", "ck3", "2", "-file", out], capture_output=True)
    print(f"sample: {out}")
    kill()


def kill():
    if WIN:
        vm("taskkill", "/f", "/im", "ck3.exe")
        vm("taskkill", "/f", "/im", "CrashReporter.exe")
        time.sleep(2)
        return print(status())
    subprocess.run(["pkill", "-9", "-x", "ck3"])
    time.sleep(1)
    print("killed" if not pids("ck3") else "still running")


def tail(path, n):
    try:
        with open(path, errors="replace") as f:
            return "".join(f.readlines()[-n:])
    except OSError:
        return f"(no {path})\n"


def snapshot(name):
    """Takes a snapshot of what the game shows (src/app/snapshot.h) into DEST/snapshots/NAME.json: begins recording,
    then writes once the mod has run the few ticks it needs (it says "not yet" until then). Returns the core's
    last answer."""
    answer = core("snapshot", "begin")
    if "recording" not in answer:
        return answer
    for _ in range(50):
        answer = core("snapshot", "write " + name)
        if not answer.startswith("not yet"):
            return answer
        time.sleep(0.05)
    return answer


def main():
    global WIN
    if sys.argv[1:2] == ["--win"]:
        WIN = True
        del sys.argv[1]
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("launch"); s.add_argument("--no-build", action="store_true"); s.add_argument("options", nargs="*")
    for name in ("status", "health", "tip", "quit", "kill", "front", "build", "reload", "play", "offline", "online"):
        sub.add_parser(name)
    s = sub.add_parser("probe"); s.add_argument("name"); s.add_argument("arg", nargs="?", default=""); s.add_argument("--here", action="store_true")
    s = sub.add_parser("tree"); s.add_argument("mode", nargs="?", default=""); s.add_argument("--under", default=""); s.add_argument("--brief", action="store_true")
    s = sub.add_parser("nav"); s.add_argument("mode", nargs="?", default="")
    s = sub.add_parser("type"); s.add_argument("text")
    s = sub.add_parser("click"); s.add_argument("target"); s.add_argument("--full", action="store_true")
    s = sub.add_parser("say"); s.add_argument("text")
    s = sub.add_parser("shot"); s.add_argument("name", nargs="?", default="")
    s = sub.add_parser("core"); s.add_argument("command", nargs="?", default=""); s.add_argument("arg", nargs="?", default="")
    s = sub.add_parser("spoken"); s.add_argument("since", nargs="?", default="")
    s = sub.add_parser("snapshot"); s.add_argument("name")
    s = sub.add_parser("key"); s.add_argument("keys", nargs="+")
    s = sub.add_parser("voice"); s.add_argument("state", choices=["on", "off"])
    s = sub.add_parser("log"); s.add_argument("n", nargs="?", type=int, default=20)
    a = ap.parse_args()
    if a.cmd == "launch": launch(a)
    elif a.cmd == "status":
        print(status())
        for w in build_warnings():
            print(w)
    elif a.cmd == "play":
        if pids("ck3"):
            sys.exit("the game is already running: " + status())
        subprocess.check_call([os.path.join(SCRIPTS, "build.sh")])
        subprocess.check_call([os.path.join(SCRIPTS, "run.sh"), "--play"])
    elif a.cmd in ("offline", "online"):
        if not WIN:
            sys.exit("offline and online are for the VM: `ck3.py --win offline`")
        win_online(a.cmd == "online")
    elif a.cmd == "build": build()
    elif a.cmd == "reload": reload_core()
    elif a.cmd == "core": print(core(a.command, a.arg), end="")
    elif a.cmd == "spoken": print(core("spoken", a.since), end="")
    elif a.cmd == "snapshot": print(snapshot(a.name), end="")
    elif a.cmd == "key": press(a.keys)
    elif a.cmd == "voice": print(core("voice", a.state), end="")
    elif a.cmd == "health": print(get("/health", 5) or "dev server unreachable; run `ck3.py status`", end="")
    elif a.cmd == "probe": print(probe(a.name, a.arg, a.here), end="")
    elif a.cmd == "tree": tree(a.mode, a.under, a.brief)
    elif a.cmd == "nav": nav(a.mode == "all")
    elif a.cmd == "type": print(core("type", a.text), end="")
    elif a.cmd == "tip": print(probe("tip"), end="")
    elif a.cmd == "click": print(probe("click", ("full:" if a.full else "") + a.target), end="")
    elif a.cmd == "say": print(core("say", a.text), end="")
    elif a.cmd == "shot": shot(a.name)
    elif a.cmd == "quit": quit_game()
    elif a.cmd == "kill": kill()
    elif a.cmd == "front": print(front())
    elif a.cmd == "log" and WIN:
        print(vm("cmd", "/c", "type", r"%LOCALAPPDATA%\CK3Access\dev\loader.log") or "(no loader.log in the VM)", end="")
        game = vm("cmd", "/c", "type", WIN_USER + r"\logs\game.log") or "(no game.log in the VM)\n"
        print("== game.log\n" + "".join(game.splitlines(keepends=True)[-a.n:]), end="")
    elif a.cmd == "log":
        print("== loader.log\n" + tail(os.path.join(DEST, "loader.log"), a.n) + "== game.log\n" + tail(os.path.join(USER, "logs", "game.log"), a.n), end="")


if __name__ == "__main__":
    main()
