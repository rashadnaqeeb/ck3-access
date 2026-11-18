# Runtime, navigation, and speech

How a tree of raw widgets becomes a navigable, speakable interface. Sits above the reader
(04-widgets.md) and the input layer (05-input.md). The design is taken from three shipped
accessibility mods that converged independently on the same shape: Factorio Access,
Tangledeep Access, and Civ-V-Access. We reuse their patterns; the only novelty is that we
read a live C++ widget tree out of memory instead of being handed a UI model. All of this
lives in the hot-reloadable logic DLL (01-architecture.md).

## The per-frame pump

The Present hook (once per frame, render/UI thread) is the heartbeat and the single place
all reads and all speech happen. Input capture and the dev server only enqueue; they never
read game state or speak directly. Each frame: read pending keys, re-resolve the
accessible cursor against the freshly built widget tree, decide what if anything should be
spoken, speak the delta. Never speak every frame; never cache a widget value - read the
live widget at speak time. This matters more here than in the reference mods because CK3
rebuilds its widget tree constantly.

## The accessible cursor

A pointer to one node in the tree, the equivalent of screen-reader focus. Because the
engine reallocates widgets, the cursor is stored as an identity that survives a rebuild,
not a raw pointer (two-tier identity below). Speech fires on events: cursor moved, focused
value changed, new window opened, query key pressed.

## Speech: one chokepoint, composed messages

All speech goes through a single function taking a composed message, never raw strings
scattered through the code. A fluent MessageBuilder accumulates fragments (joined with
spaces) and list items (joined with commas) so collaborating functions each append a piece
without coordinating punctuation. Spam-avoidance lives at the producers (speak only on a
real transition, or differentially), not in a central filter. Speech reaches the screen
reader via Prism (the modern Tolk successor: one C ABI statically unifying the NVDA client
and other backends, degrading to SAPI). The final speak call and its ring-buffer log live
in core so the dev server's /speech read-back works across logic reloads (02-dev-loop.md);
composition lives in logic.

## Navigation framework: key-graph spine, table view, tabs

Decided after reading both candidate designs in full.

The spine is the key-graph model (Factorio/Tangledeep): every screen is a graph of nodes
(controls) and directional edges, rebuilt every frame and thrown away. Focus lives outside
the graph in persistent state and is recovered after each rebuild by a two-tier identity
(Tangledeep's ControlId). Tier one is the backing object - our native widget pointer -
compared by reference, which follows a widget that moved or rescrolled. Tier two is a
structural key - window name plus widget name plus row index - compared by value, which
follows a logical slot when the engine destroyed and recreated the widget. If both miss,
fall back to the nearest survivor in canonical reading order, then to the start node. This
rebuild-and-recover design is almost purpose-built for CK3's churning tree, which is why
it wins the spine over Civ's build-once, named-control BaseMenu (that model assumes a
human pre-declared each control, and preserves the cursor only by index clamping, which
thrashes when one reused window reshapes per datacontext).

General movement uses the widget tree's own parent/child structure: down and up step
through meaningful siblings, right and left descend and ascend a level. This sidesteps the
key-graph's one weakness for us - synthesizing 2D directional edges from a flat tree - and
reserves geometric edges for true grids.

Tables get a dedicated view, taken close to verbatim from Civ's BaseTable and hosted
inside the graph as a node type, the way Factorio layers its grid on the key-graph. CK3 is
table-heavy and BaseTable's contract fits: rebuild the row list from the model on every
nav, opaque row objects, an integer cursor re-clamped after rebuild, a live filter
predicate, per-cell column-header dedupe, sortable columns. Rebuilding the full logical
list makes CK3's pagination and scrolling irrelevant. A homogeneous run of same-template
children bound to a list datacontext is detected as a table generically, so it works on
mod-added lists too.

Tabs are a parent layer over the active tab's graph, with their own nearest-survivor
recovery (Factorio's TabList): tab removal recovers the tab, and the tab's graph recovers
the node.

TypeAheadSearch and the polymorphic announce/tooltip-dedupe code from the Civ mod lift
over as-is, since they operate on strings regardless of substrate.

## Context routing: the handler stack

Keys route through a priority handler/context stack carried from the prior mods: the
topmost handler claims the keys it owns and the rest fall through, so the same physical
key means different things in different screens with no central switch. Opening a window
or modal pushes a context; backing out pops it; cursor state is per-context, so leaving a
multi-step flow returns the player where they were. When the active top-level window
changes, the cursor re-homes to it and the new context is announced.

## Deferred

- Direct-query hotkeys (gold, date, alerts) that read known widgets without navigating.
- The map's graph navigation (title hierarchy plus adjacency); parts in 09-agami-notes.md.
- Event auto-announce/auto-focus and pause-awareness.
- The optional in-game companion mod, only if a needed value is never rendered anywhere
  we can read.
