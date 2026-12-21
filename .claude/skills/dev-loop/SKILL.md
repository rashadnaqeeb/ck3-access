---
name: dev-loop
description: Driving the running Crusader Kings III with the mod in it, on the Mac or in the Windows VM - tools/ck3.py (launch, reload, key, type, nav, spoken, shot, core, probe, quit), tools/walk.py, tools/dlc.py, the dev server, probes and logs. Load before launching, reloading or sending any input to the game.
---

# The dev loop

First: **Claude does not launch, quit or send input to the game unless the user has said so for the current
stretch of work** (an explicit go-ahead, or an ongoing task the user handed over). If the user may be at the
keyboard in the game, do not launch, kill, reload or press keys. A launch costs minutes.

## Muted, always

- **A dev run is MUTED: the mod records what it would say and sends nothing to the screen reader** (the user,
  2026-11-18, after a session that talked over them). Check a change with `key` and `spoken`. Turn the voice on
  only when the user asks to listen, and off again before driving the game. `say` is always heard: use it only on
  request.
- `core status` says "the screen reader is not connected" in a muted run: that is the proof, look for it.
- **After a `reload`, check that `core status` still says MUTED** when the game was started with `play`. A reload
  starts the core afresh; on 2026-11-18 one came back speaking and talked over the user. `voice off` marks the
  process muted so the next core keeps it; `ck3.py probe env CK3ACCESS_MUTE=1` sets the mark by hand.

## `uv run tools/ck3.py <command>`, the one client

Hot reload is the normal way to work: `reload` replaces the core in about a second while the game stays where it
is. Only a change to the loader itself, or to `src/host.h`, needs a relaunch.


- `launch`: build, start unfocused and muted, wait until widgets exist, report the front app before and after.
- `status`: not running / starting / loading or stalled / running / CRASHED. **Run it after any call that times
  out, before relaunching anything.**
- `reload`: build, put the new core into the running game, print its status and what it said. A failed build
  prints the compiler's errors and "BUILD FAILED: nothing was reloaded": read the output whole before believing
  anything measured after it.
- `key NAME...`: press keys INSIDE the game one by one and print what the mod said after each (`up`, `enter`,
  `shift+tab`, `ctrl+down`, `a`). `type TEXT`.
- `nav [all]`: the screen as the mod has it, every stop with its size and the rows around focus; `all` for
  everything. Use it, not `core nav` (Game Rules alone is 100 rows).
- `spoken [SINCE]`: what the mod has said, by index.
- `shot [NAME]`: the game saves its own frame (its screenshot function, queued on its render thread: no focus, no
  macOS permission, works in the background) and prints the picture's path; Read it, and describe it to the user
  in words, never show it. Pictures stay in the dev folder's `shots/`, never the repo.
- `core [CMD] [ARG]`: `status`, `dump` (what the scan sees), `screens` (the stack), `loc KEY`, `fail [fault|fault_locked]` (the last faults inside the game-state lock with the current data contexts set, to check `game::text::recover`),
  `fail_screen KEY`, `nav contexts`, `frontend` (the front end's own state: the list of saves read), `click NAME` (the game's own click on the visible button of that .gui name),
  `shortcut KEY` (the game's own keyboard shortcut for the key, `t`, `space`, `pageup`, `shift+s`: works with the
  game in the background, unlike a pushed key; `key cmd+down` pushes Command).
- `voice on|off`, `say TEXT`, `play` (start the game for the user: in front, with sound, speaking).
- `tree [all|info] [--under NAME] [--brief]` (one widget's part of the tree; only widgets with a name, a text or a
  tooltip), `tip`, `click TARGET [--full]`, `probe NAME [ARG] [--here]`, `build`, `log`, `front`.
- `quit`: the game's own Exit button (main menu only). A game still running 15 s after Exit to Desktop is a bug to
  look at, never just "slow": `quit` says so and saves a sample before it kills. `kill`: force-quit.

## Pressing keys safely

- **Read what is focused before pressing Enter, Left or Right.** `key` prints the row each press landed on; a
  blind Enter on the main menu's "Start" began a new game on 2026-11-18, and a Left meant for a section header
  changed a slider. Do not chain a key after one whose result decides whether it is safe.
- On Join Game, Enter on ANY cell of the list joins a stranger's game, and Host Game's last button puts a game
  online under the player's account: read the list with arrows only and leave those buttons alone unless the user
  asks.
- Leave the user's settings as they were: Discard Changes, or step back, before closing Settings. A slider at its
  maximum does not move right, so "right, then left" is not there-and-back (on 2026-11-18 that left Master volume
  at 90%). Read the value first and step away from the end it is at.
- A search typed with `core type` stays active: `Space` is then a search character, not the tooltip key. Press
  `escape` ("Search cleared") first.

## Checking

- `uv run tools/walk.py [record | only NAME...]`: the regression walk of the front end (30 s; the game running,
  muted, at the main menu). It opens every modelled screen and CHECKS what does not drift: the screen is the
  model's (not the fallback; no model gave up), it has the Tab-stops recorded, no row is unlabelled or empty.
  Changed WORDS are only reported ("words"): the game's state moves (the Character of the Week, the save Continue
  offers), and the words are the replay's to check. It snapshots every screen into `snapshots/new/` and checks the
  replay reads each as the game did. `record` (after reading what it says) keeps the readings and makes the new
  snapshots the replay's. It presses Enter only on a row it has just read back, and reads the main menu last (the
  game stops suggesting an achievement once the multiplayer screens have been open). The multiplayer checksum is
  left out of the words.
- `uv run tools/walk.py ingame [record]`: the same in a game (a few minutes; from the main menu). It loads the
  fixed save `ck3access_walk` (this machine's save games; make it again with Save Game from any game if it is
  lost), runs each scenario of `INGAME` (keys, and console commands that make a state the save lacks: an event
  fired with `event debug.0002`, a toast, a message pop-up; a relative's window), and leaves for the main menu
  WITHOUT SAVING, so nothing a scenario did stays. It never unpauses. A new in-game screen gets a scenario there,
  set up by console when the save does not show it. It leaves Continue offering that save.
- The first run after a game patch verifies the game's files for a minute at the main menu: Continue and Load say
  "No Save Game found" and the multiplayer buttons are disabled until it is done. The walk fails then; wait.
- `core status` shows the cost per frame ("tick cost"). Look at it with a new screen open, and with its longest
  list: under half a millisecond is normal; the Encyclopedia's All Pages (5,801 rows) is 1.5 ms.
- `uv run tools/dlc.py [off | mods ID... | on]`: every DLC off (the game's own `dlc_load.json`), for walking the
  game a player without DLC has; `mods` loads Steam Workshop mods as Paradox's launcher would (never one whose
  `supported_version` is older than the game: an outdated RICE crashed the game at load); `on` puts it back.
  **Before a release: `dlc.py off`, launch, walk, quit, `dlc.py on`.** Every screen must still be read by its own
  model (content may go, a model may not fall back).

## Snapshots and the replay

- `uv run tools/ck3.py snapshot NAME`: the game's whole widget tree, every answer the mod asked of the game while
  it was taken (tooltips, localization, expressions, the data behind lists; `src/game/record.h`), the tooltip of
  every button shown, and the mod's own reading, into the install folder's `snapshots/NAME.json`
  (`src/app/snapshot.h`). The walk takes one of every screen it reads.
- `uv run tools/replay.py`: `build/mac/ck3replay` runs the real `src/app` against each snapshot (the stand-in game
  is `tests/replay/fake_game.cpp`), as taken and with each key sequence of `tools/replay_cases.json`, and compares
  the reading, the speech, the calls into the game (a click, a key handed over) and the questions it had no answer
  for with what was recorded. `show NAME [KEYS]` prints one; `fidelity` compares the replay's reading with the
  game's at the moment it was taken (right after the walk, with the same code, they must match: the walk checks).
- The stand-in game changes nothing: a click is written down, not acted on. A sequence that needs the game to
  react (Enter opening a window) is a new snapshot taken after it, in the walk, not a key in the replay.
- A snapshot does not move on, so a difference is the code's. Retake them (the walk) after a game patch or when a
  screen comes to need an answer it never asked ("not recorded" in the replay's output).

## When something goes wrong

- A crashed game can look alive (CK3 has its own crash reporter process). `status` decides.
- Read the cause before relaunching: `sample ck3 2 -file out.txt` gives every thread's stack with real function
  names; the loader's `loader.log` (the core logs there too) and the game's output `game.out` are in the install
  folder; the game's own logs are under the user folder's `logs/`.
- Steam patches the game the moment it stops running, on either machine, without a word: the first sign is the
  core's first log line naming an unknown build. Then the `game-patch` skill.

## Underneath

- `tools/mac/build.sh [probe ...]` builds into `~/Library/Application Support/CK3Access/dev` (the loader is skipped
  while the game runs); `tools/mac/run.sh [game options]` starts the game directly with the loader injected, muted
  (FMOD's "no sound" output) and with the app's self-activation refused.
- The dev server (loopback port 8772, only with `CK3ACCESS_DEV=1`, which `run.sh` sets; only for requests with the
  header `X-CK3Access: dev`). `ck3.py` sends the header; by hand:
  `curl -H 'X-CK3Access: dev' 'http://127.0.0.1:8772/health'` (never touches the main thread),
  `/sym?name=<mangled>`, `/core?cmd=<command>[&arg=...]`, `/reload`, `/probe?name=<probe>[&arg=...][&thread=here]`.
- Probes (`probes/`, research tools): one .cpp exporting `probe_run` (`src/host.h`), run once on the game's main
  thread under the fault guard (a bad pointer comes back as "FAULTED", the game lives). So far:
  - `hello`, `text`, `tip`, `speak`;
  - `tree` (`arg=all`, `arg=info`);
  - `sdl` (`arg=esc` pushes Escape);
  - `click` (`arg=name`, `name@ancestor`, `text=Label`, prefix `full:` for press and release events);
  - `gfx` (what draws the widget whose text is ARG, and the bytes where button states live);
  - `rules` (the Game Rules window's data; `next:N` / `prev:N` press a rule's arrow);
  - `tok` (the lexer's number for a .gui word, the number a `SetProperty` compares against);
  - `helper` (the tag tooltip widgets the game keeps until exit; reads only, works with `--here` in a hung process);
  - `env` (reads or sets a variable of the game process);
  - `ctl` (every check box, slider and dropdown with its state; `diff:LABEL` compares sibling buttons byte by
    byte; `expand:N`, `inc:N`, `dec:N`, `check:N`, `scroll:N` call the engine on the Nth one);
  - `tag` (the texts on screen that carry a link; `arg=GAME_CONCEPT,culture` resolves one and prints the tooltip).
  - `map` (in a game, PAUSED: provinces by id, `arg=45,50`: name, terrain, neighbours, the barony's de jure chain).
  - `cam` (the map camera: `zoom:N|min|max`, `at:X,Y` the province in the in-memory image, `pan:ID`);
  - `prov` (under the game-state lock: `arg=45` the hover tooltip and text-engine lines, `45|[PROVINCE...]` one
    expression, `45|select` the game's own click);
  - `units` (every army and fleet: where, where to, owner);
  - `geo` (PAUSED: `tree:ID` neighbours and both title trees, `regions:ID,ID`, `fog`, `river:X,Y`, `modes`);
  - `pass` (a game key past the mod's filter, `pageup:5`; pushed keys did not reach the map-mode shortcuts:
    use `core shortcut t`);
  - `mapview` (PAUSED: `mode`, `defines`, `cost:ID`, `tip:ID,TIER`, `frame:ID,TIER`), `mapaudio` (`params`, `dist`:
    the map's sound as FMOD has it), `bench` (what a whole-map scan costs);
  - `grid` and `gridall` (a grid's data model; whether it builds only the entries in view, `clear:NAME`);
  - `planner` (the activity planner's stage, the phase being edited and the places offered; reads only);
  - `queue` (one console command put in the console's queue, for the game to run on its next update);
  - `ctx` (a widget's data contexts up its chain: `arg=ANCESTOR#N`, the Nth visible button under ANCESTOR;
    `ANCESTOR#N|[DistrictType.GetName]` also evaluates the expression in them, as `game::text::evaluate_in` does);
  - `console` (one console command, its answer printed: `probe console 'effect add_gold = 100'`, `help` lists them).
    It holds the game-state lock itself and runs the command under a nested guard, so an effect that faults cannot
    leave the lock held (one did, and the next load hung); an effect that rolls dice (`start_scheme`) faults from it.
    `character:N` takes the HISTORICAL id. A popup: `message_filter_type = custom_message`.
    Dev runs start in debug mode (`run.sh` passes `-debug_mode -suppress_error_log`), so every command works;
    ironman and multiplayer refuse them all. Making the game show things on demand: `effect send_interface_toast =
    { title = x desc = y }` (a toast), `effect send_interface_message = { type = event_generic_neutral
    message_filter_type = character_health title = x }` (a message-feed entry; the filter type decides feed, toast
    or popup). Test saves may be ruined freely.
- `uv run tools/gamepath.py` finds the install through Steam's library files (`CK3ACCESS_GAME_DIR` overrides) and
  prints the build's identity.

## The game in the VM

Only when the user has asked for the VM in this conversation, through the `parallels` skill.

- **The VM game runs beside the Mac's only OFFLINE** (they share a Steam account; an online VM game got the Mac's
  Steam logged off on 2026-11-18, "Logged In Elsewhere"). `uv run tools/ck3.py --win offline` cuts the VM's network
  card and restarts its Steam in offline mode; `--win launch` refuses while the VM is online. `--win online` brings
  both back for Steam to patch the game, only while no CK3 runs on either machine; then `--win offline` again. Offline,
  Host Game and Join Game are shut: walk the front end with `walk.py --win only` and every other screen.
- The Windows game has its own user folder on the VM's disk (`%LOCALAPPDATA%\CK3Access\userdir`, `-userdir` in
  `tools/win/run.ps1`, which copies the walk save in from the shared folder): its logs, settings and saves are there,
  never in the folder the Mac's game uses. `ck3.py --win log` shows its game.log, `--win shot` copies its picture out.
- A Windows run on a build not yet verified (after a patch): `CK3ACCESS_ANY_BUILD=1 uv run tools/ck3.py --win launch`.
- **`ck3.py --win core rowcheck`** checks the Windows binding in the running game in seconds (every kind of row, each
  against what only the true place gives; PASS, FAIL or SKIP each; a sabotaged offset fails it). Run it at the main
  menu, then `walk.py --win load` (into the walk save, to the hub) and again: the in-game rows need a game. It is how
  Windows is checked after a port or a new row; the full walks are slow there. Works on the Mac too.
- Before the first launch: `vmps tools/win/volume.ps1 mute` (the VM's sound comes out of the Mac, and a screen
  reader runs in it); unmute when done, it was unmuted.
- `uv run tools/ck3.py --win <command>` is the same client (`launch`, `status`, `reload`, `core`, `spoken`, `nav`,
  `key`, `type`, `kill`, `log`, `health`, `quit`, `shot`, `snapshot`, `probe console`), and `uv run tools/walk.py --win [ingame]` the walk (in a game ten
  minutes; a screen with no Windows reading recorded is compared with the Mac's). `quit` there also
  reports the exit code and what the event log says: anything but "exit code 0" is a bug to look at.
- `vmps tools/win/build.ps1` builds (in the VM, on its own disk). **After a build that FAILED nothing may be
  launched**: read the build's last line first. `vmps tools/win/run.ps1` starts the game through
  `ck3access_launch.exe` with `-dx11` (`-Voice`: the mod speaking to the reader there, the game silent; `-Direct`:
  no launcher, for the stand-in; `-UnknownBuild`; `-Play`).
- The Windows game takes one to five minutes to reach its menu in the VM, and lists the saves slowly (a shared
  folder), so everything is slower. `prlctl` loses an answer now and then and the client
  asks again (requests carry an id; the server never runs one twice).
- Other VM scripts: `copy_exe.ps1` (the installed exe and its build's identity, out to `build/windows-new/`),
  `ended.ps1` (holds the running game and says how it ended: exit code, crash reporter, event log), `loads.ps1`
  (every library the game maps as it starts, in order, with paths: "why was the stand-in beside ck3.exe not picked
  up").
