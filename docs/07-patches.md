# Surviving game patches

Native mods are usually fragile because they hardcode addresses a recompile moves. This
project is built so a patch is a short, mostly-scripted checklist instead of a fresh
investigation.

## What a patch changes vs what it doesn't

A patch recompiles ck3.exe. Almost every absolute number moves: function addresses,
vtable locations, sometimes struct member offsets. We therefore never hardcode an address;
a stale address means reading garbage and speaking it confidently, the worst failure for a
blind player.

What does not move:

- Class names. The mangled RTTI strings (e.g. .?AVCPdxGuiTextbox@@) come from source
  class names, which Paradox renames rarely.
- Semantic structure. A textbox still has a text field; a widget still has children.

So we anchor on names and structure, never on numbers.

## Two tiers, different cost

### Tier 1: locating objects (automatic, zero maintenance)

Vtables and live instances are found at runtime by searching RTTI for the class name and
computing the current address relative to the live module base. The same code finds the
right address today and after a patch. A patch that only shuffles code (the common case)
is handled silently on next launch. Implemented by resolve_vtable / classify_vtable
(moving into core).

### Tier 2: struct member offsets (scripted, occasionally supervised)

RTTI gives class identity, vtable, and bases, NOT field offsets. Offsets (text +0x390,
name +0x1B8, and later children, visibility, screen rect) come from analyzing the code
that touches those fields, via the disassembler.

The key move: we do not hardcode the offset value, we encode the procedure that finds it.
Not "text is at 0x390" but "text is the std::string member that CPdxGuiTextWidget's layout
method writes into, just past the name field." That rule, run on today's binary, outputs
0x390; run on a future binary, it outputs the new offset. The rule is anchored on the
name-resolved class and a structural pattern, so it travels across versions.

With the dev loop up (02-dev-loop.md) there is also a live cross-check: a probe can
re-derive an offset empirically in the running game (find the std::string members of a
known widget) and compare against the static rule's answer. Two independent derivations
agreeing is the standard for locking an offset into offsets.h.

## Patch-day runbook

1. Detect. The mod carries a version canary: on load it records the game build and runs
   self-checks against its anchors (does the resolved textbox have a readable std::string
   where text should be). On failure it logs loudly, reports it on /status, and refuses to
   speak suspect data rather than guessing. (Open probe 6 in 03-facts.md; not built yet.)
2. Re-run tools/rtti_dump.py on the new ck3.exe. Regenerates the vtable map; confirms
   class names and inheritance unchanged; flags renames/removals.
3. Re-run tools/disasm.py to re-derive member offsets by the finding rules; regenerate
   offsets.h. Today this needs a light supervised read of the result; the goal is fully
   encoded rules, push-button.
4. Rebuild and validate: recompile, launch, confirm the canary passes and /tree reaches
   plausible, readable widgets.

A code-only patch is invisible to us. A field-reordering patch means re-running step 3.
Only a hard class refactor that breaks a finding rule needs a one-rule human/LLM tweak.
Cost scales with how structural the change is, not with how many addresses moved.

## Why we trust offsets derived offline

Static and live agree exactly. Statically, rtti_dump.py put the CInterfaceApplication
vtable at RVA 0x4093158. Live, the mod resolved it by name to 0x7FF6A9063158 with module
base 0x7FF6A4FD0000; the difference is exactly 0x4093158. The number in the file on disk
and the number the game uses at runtime are identical, so an offset derived statically is
valid in the live process and vice versa. That lets us do heavy work offline and trust it
in the game - and, symmetrically, derive things live via probes and trust a static lock.
