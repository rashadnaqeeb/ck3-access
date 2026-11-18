# Input and clicking

Reading the screen is one half. The other half is acting on it: activating a widget (left
click), context actions (right click), surfacing tooltips (hover), and triggering
window/shortcut keys. Planned, not built; the rect offset it depends on is open probe 3
in 03-facts.md.

## What "clicking" has to cover

- Activate the focused widget (the left-click action that runs its onclick).
- Right-click / context where the UI uses it.
- Hover. CK3 composes much of its information into tooltips built only when the cursor is
  over a widget. To read a tooltip we must make the engine compose it: hover first.
- Top-level shortcuts (windows/buttons bound to a key via shortcut= in the .gui).

## Approach A (primary): synthesize a real click at the widget's screen rectangle

Every widget carries its computed on-screen position and size as members (the layout
result), read the same way as text. To click a widget:

1. Read the widget's absolute screen rect from its members.
2. Translate to OS screen pixels: add the game window client origin (ClientToScreen) and
   account for UI scale / render-resolution mapping (derivable from the root tree size vs
   the window client size).
3. Send a real click with SendInput (move + left down/up), optionally restoring the prior
   cursor position.

Why this is the starting point:

- It uses the game's own input path, so all side effects (click sound, state change, menu
  open, selection) happen naturally. No need to understand onclick internals.
- It is precise because the rect comes from the live widget, unlike the OCR mod's fixed
  1920x1080 coordinates.
- The same cursor positioning is the tooltip trigger: hover, wait for composition, read.
- Minimal new reverse engineering: only the rect offsets, wanted anyway for navigation.

Costs: the widget must be on-screen and unobstructed; the real cursor moves briefly; the
coordinate math must respect window position and UI scale (all readable, not guessed).
Paradox reads raw mouse state, so SendInput beats posting WM_LBUTTONDOWN messages.

## Approach B (later, hardening): call the widget's activate method directly

Find the method that runs a widget's activation and call it from injected code (thiscall,
rcx = widget) on the pump. Pros: no cursor movement; works for off-screen or obstructed
widgets; deterministic. Cons: more RE, and calling engine functions from injected code is
the riskiest native interaction (the probe guard mitigates during development,
02-dev-loop.md, but shipped code gets no second chances). An enhancement once A works.

## Approach C (supplementary): inject the bound shortcut key

For widgets/windows declaring shortcut= in the .gui, synthesize that key with SendInput
and let CPdxGuiShortcutManager activate it. Free where it applies, but most dynamic list
items have no shortcut: partial coverage, not a general solution.

## Sequence

1. Lock the rect offsets (same probe/constructor pass as the read-side layout).
2. Implement A: rect to click / hover. Working activation and tooltip reading across the
   whole UI with little new RE.
3. Add C opportunistically for top-level shortcuts.
4. Add B where A's on-screen requirement hurts.

## Navigation key capture (separate from clicking)

Driving the accessible cursor (arrows/tab/activate) needs our keys captured and, ideally,
suppressed from the game. Whether WH_KEYBOARD_LL can suppress against CK3's raw input
reading is open probe 1 in 03-facts.md - the project's top unresolved risk. The prototype
polls GetAsyncKeyState in the Present hook, which works for dev triggers but cannot
suppress; the real mod needs the probe answered. Once captured, keys route through the
handler stack (06-navigation.md).
