# Reading the tree and identifying widgets

The reader half of the mod: how a live heap of C++ widget objects becomes labeled,
navigable structure. The acting half is 05-input.md; the layer above both is
06-navigation.md.

## The tree walk

Top-down from the CInterfaceApplication singleton (found by vtable scan, 03-facts.md):
locate its member pointing at the GUI root, then recurse children. Top-down is the point -
it recovers real structure (window containment, order) rather than the flat heap census
the prototype did. The walk runs on the frame pump only, is rebuilt on demand (never
cached), and reads for each widget: class (RTTI via classify_vtable), name, text,
visibility, screen rect, children. Blocked on locking the CPdxGuiWidget base layout (open
probe 3 in 03-facts.md); the walk plus /tree endpoint is the first thing the logic DLL
does.

## Each widget carries its own identity, read live

- Class (RTTI). The control type: CPdxGuiTextbox = text, CPdxGuiButton = button,
  CPdxGuiContainer / CPdxGuiTree = grouping, CPdxGuiIcon = image. We always know the kind.
- Name (+0x1B8). The linchpin. CK3's .gui widgets are named by Paradox because the engine
  references them, so names are semantic: piety_value, header_text, difficulty_label,
  gold_console_button, character_title, government_type. A widget named piety_value with
  text "247" is unambiguously the piety readout. The name field appears to live on the
  CPdxGuiWidget base, so identification is generic, not per-class (verify on the base -
  part of open probe 3).
- Text (+0x390). The content or label itself.

## Tree position gives context

Every widget has a chain of named ancestors. A leaf named "name" inside "council_window"
is a councillor's name; the same leaf inside "character_window" is the character's name.
The active window container's own name tells us which screen is open - how the mod knows
context and announces structure ("Council window, position 1 of 5"). Same-named leaves
disambiguate by ancestry.

## The game's own .gui files are the semantic bridge

Not per-screen hand-authoring. The shipped .gui files define every window and its named
widgets, their types, text bindings, onclick actions, and bound shortcuts. We parse them
offline, once, into a name-to-meaning map: marriage_button in marriage_window has this
onclick and this shortcut; the label for piety_value is the adjacent piety_label. At
runtime the live widget's name and window cross-reference that map for authored role,
clean label, interactivity, and trigger. The runtime gives the live tree with names and
values; the static map gives what the names mean. Automated extraction from the game's
own data, so it scales across the whole game and DLC with no per-screen authoring.

## Hard cases, handled honestly

- Unnamed/decorative widgets (anonymous layout boxes, backgrounds): filtered out (no
  name, no text, no onclick); a leaf still inherits context from named ancestors.
- Icons with no text (gold icon, trait portrait): fall back to the sprite/texture name
  (the gfx/... strings seen in dumps) or, generally, the tooltip. Tooltips are the
  universal escape hatch: hover, let the engine compose it, read it (05-input.md). CK3
  packs huge detail into tooltips, so hover-and-read answers "what is this" for almost
  anything name and text do not.
- Dynamic list items (vassal rows): often share a generic widget name but differ by
  datacontext. The row's own text (the vassal's name) usually identifies it; read the
  datacontext binding only where text is not enough.

## Generic baseline, optional polish

Class + name + text + tree context gives a usable, labeled, navigable readout for ANY
screen automatically. That is what avoids the per-screen labor that killed the prior
attempts. On top of that baseline - exactly as a desktop screen reader layers app-specific
scripts over UI Automation - we add light per-screen hints only where they genuinely help
(present council slots as a clean list, suppress a redundant decorative label). Additive
refinements, never a prerequisite for coverage.

## Layered identification, in order

1. Class (RTTI) - control type.
2. Name - semantic id, the primary identifier.
3. Text - content/label.
4. Tree position - context (which window, grouping, order).
5. Static .gui map (offline parse) - authored role, label, action, shortcut.
6. Tooltip (on hover) - meaning for icons/unlabeled widgets.
7. Datacontext (list rows) - which entity a row represents (advanced; text usually
   suffices).
