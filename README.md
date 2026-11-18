# CK3 Access

A screen-reader accessibility mod for Crusader Kings III, in the spirit of the author's
prior mods (Civ-V-Access, OniAccess, Factorio Access, Tangledeep Access, wotr-access):
make the game fully playable by a blind player through speech, with no OCR.

CK3 (Clausewitz/Jomini, native C++, no Lua, no managed runtime) gives a mod no scripting
seam, so this is a native in-process mod injected via a proxy version.dll. It reads the
engine's live GUI widget tree directly and (planned) drives input by synthesizing precise
clicks and key presses.

Because the game takes 10+ minutes to load, the mod is architected around never
restarting it during development: a small permanent core DLL hosts a loopback dev server,
a hot-reloadable logic DLL holds the mod proper, and one-shot compiled probe DLLs are the
native equivalent of a REPL into the live game. See docs/02-dev-loop.md.

## Status

Early. The make-or-break feasibility is proven in the live game: in-process foothold,
per-frame Present hook, RTTI name-anchoring, and reading composed widget text as plain
std::strings. The current code is a single-DLL prototype; the core/logic split, the dev
server, the tree walk, input, and speech are designed but not built. Current phase target:
the main menu as the first fully navigable, clickable, spoken screen (docs/08-roadmap.md).

## Docs

- docs/01-architecture.md - why native injection, why structured reading, the three
  binaries (core / logic / probes), the language decision.
- docs/02-dev-loop.md - the dev server, hot reload, and probe workflow; the center of how
  this project is built.
- docs/03-facts.md - proven milestones, confirmed numbers (vtables, offsets), toolchain,
  and open probes. Start here when resuming.
- docs/04-widgets.md - reading the tree and turning raw widgets into labeled elements.
- docs/05-input.md - the click / hover / shortcut plan and the key-capture question.
- docs/06-navigation.md - the frame pump, speech chokepoint, and navigation framework.
- docs/07-patches.md - how name-anchoring plus scripted offset re-derivation makes a game
  patch a checklist instead of a rewrite.
- docs/08-roadmap.md - build order, risks, and the main-menu milestone.
- docs/09-agami-notes.md - reusable parts from the prior OCR mod.
- docs/rtti-map.txt - generated full RTTI class map (large; regenerate with
  tools/rtti_dump.py).

## Layout

- src/proxy/version_proxy.cpp - the injected DLL (current single-DLL prototype: foothold,
  Present hook, RTTI resolver, guarded readers, scan scaffolding). Being split into
  src/core (permanent: pump, dev server, module loader, primitives) and src/logic
  (hot-reloadable: walk, navigation, speech) per docs/01-architecture.md.
- tools/rtti_dump.py - static: extract the class hierarchy, vtables, and virtual method
  addresses from ck3.exe (pefile).
- tools/disasm.py - static: disassemble methods to recover member offsets (capstone).
- scripts/build-proxy.sh - build the DLL with clang-cl (x64).
- scripts/deploy-proxy.sh - deploy/revert into the game binaries dir.

## Build / deploy / revert

    bash scripts/build-proxy.sh        # -> dist/version.dll
    bash scripts/deploy-proxy.sh       # install (game must be closed)
    bash scripts/deploy-proxy.sh -u    # revert to stock

Probe output is written to
%USERPROFILE%\Documents\Paradox Interactive\Crusader Kings III\logs\ckaccess_probe.log.
Once the dev server lands, development happens over http://127.0.0.1:8772 against the
running game instead of the log cycle.
