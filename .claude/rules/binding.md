---
paths:
  - "src/game/**"
  - "src/mac/game_binding.cpp"
  - "src/mac/game_build.cpp"
  - "src/win/game_binding.cpp"
  - "probes/**"
---

# The game binding and reading the game

What the game's insides are is in `docs/game-facts.md` (read it before changing this code, and add to it); how to
find things in the binaries is the `binary-research` skill; the Windows side is `.claude/rules/windows.md`.

## One binding table per platform

- Code is written against names. A resolved location (address, member offset, vtable index) lives in one binding
  table per platform, never as a bare number in logic: **`src/game/binding.h` declares the table, and
  `src/mac/game_binding.cpp` (with its Windows twin `src/win/game_binding.cpp`) is the ONLY file with a symbol
  spelling, an offset, the layout of the game's string or the compiler's dynamic cast.**
- On the Mac functions resolve by name at start; on Windows the table ships with the mod, one row set per supported
  game build, behind a version gate that turns the mod off on an unknown build.
- Something new the mod needs from the game: a field in `binding.h`, a line in the Mac file (an offset with the
  function it was read from, in the format `tools/layout_check.py` reads), and an item in `docs/windows-todo.md`.
  Work is Mac-only (`.claude/rules/windows.md`, "Mac first"): the Windows row stays unknown, and the code reading
  the field must do without it there (an empty answer, the ability off), never read a guessed number.
  Then `uv run tools/bindings.py` and `uv run tools/layout_check.py`.
- Member offsets and vtable indices differ between the platforms (strings are 24 bytes on the Mac and 32 on
  Windows; vtables are ordered by different rules): a Windows number is never derived from a Mac number by
  arithmetic.
- A fact found with a probe moves into the binding when the mod starts to depend on it.

## Read the whole function before calling it or taking an offset from it

(The user, 2026-11-18: "always fully read a disassembled function rather than guessing".) Every line, and the
functions it tail-calls. Before a call, settle and write down beside the binding:

- is it static or a member (does it use x0 as `this`);
- how many arguments and in which registers;
- what it returns and how (a struct or a class by value comes back through a buffer the CALLER passes in x8:
  declare the function pointer as returning such a type);
- what it writes;
- which thread it expects.

A mangled name does not say static from member, and a demangled one does not show a return type. On 2026-11-18 a
function read by its first five lines was called as a member returning nothing: it was static and returned a
counted pointer, wrote through a stale x8, and faulted in the game. The same day a 30-line look at another function
ran past its end into the next one and was read as one. `disasm.py` prints exactly one function and warns about
x8; the full dump makes reading the callees free. Guessing is not cheaper.

## Two kinds of pointer (`src/game/gui.cpp`)

- A widget reached THIS tick by walking down from the root is read directly (`binding::class_key`,
  `binding::live_string`: a guarded read is a system call, and one per widget was 9% of the main thread).
- A pointer kept from an earlier frame (inside a node's lambda) goes through `game::is_widget` first. **`is_widget`
  means "on screen now"**: not flagged destroyed, and hanging from the root with every ancestor listing the one
  below (the game takes a destroyed widget out of its parent first; `docs/game-facts.md`). A destroyed widget still
  has a vtable, so "has a vtable" is not the test. It costs a few system calls per ancestor: for the one widget
  about to be used, never inside a walk. Never use a kept pointer without it. What it cannot tell is a new widget
  built at a dead one's address under the same parent.

## The build check

- The core's first log line (and `core status`) is the game's build: version, the program file's UUID, the two
  source revisions. A UUID that is not in `kVerified` (`src/mac/game_build.cpp`) turns the mod OFF with one spoken
  line: no keys taken, no memory read. A new UUID is added only at the end of the `game-patch` skill.
- `CK3ACCESS_ANY_BUILD=1` in the game's environment runs the mod on an unverified build, for that research only;
  `CK3ACCESS_TEST_UNKNOWN_BUILD=1` pretends the build is unknown.

## Traps

- **A layout check that passes is not proof.** The live check at start (`game::root`: every child of the root names
  it as parent) passed on Windows with the WRONG root: the member before it is the default layer, whose children
  name it too. It now also requires the root to have no parent. When a check is cheap to satisfy, ask what else
  satisfies it. `layout_check.py` passing is necessary, not sufficient.
- A wrong offset reads garbage and says it confidently, which is the worst failure for a blind player: never speak
  data read through a location that failed its check.
- **The simulation's data is another thread's** (sampled live 2026-11-19, `docs/game-facts.md`, threads): provinces,
  titles, characters and everything else the game does not build as widgets are written by the "Network/Session
  thread" under the game-state lock while the game runs, and the mod's tick is on the main thread OUTSIDE that
  lock. Widgets are safe to read in the tick; the simulation is not, unless the mod holds the lock (or runs inside
  the game's own locked update). A probe may read it only with the game paused. The mod reads it under the
  lock: `game::text::Locked` (`src/game/text.h`), as the map and the lists of characters do.
