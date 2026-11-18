# CK3 Access devlog

Dated notes, oldest first; newer work goes at the END. One bullet per piece of work: what was done, what was verified
and how, what was left open. Durable facts, rules and traps are distilled into CLAUDE.md; this file is the history
behind them.

## 2026-06 to 2026-08: exploratory phase (Windows)

- Chose native injection over a script-and-gui mod: only code inside the process can read the live widget tree
  generically. Chose structured reading over OCR. Details and numbers: docs/re_windows_prototype.md.
- Proven in the live Windows game: a proxy `version.dll` loads and forwards cleanly; `IDXGISwapChain::Present` hooked
  as a per-frame callback; classes resolved by RTTI name at run time, with run-time addresses matching the static
  ones exactly; on-screen text read as plain strings out of `CPdxGuiTextbox` objects ("Finalizing Load",
  `piety_value` = "247").
- Written but never built: a loader, reloadable core and one-shot probes behind a loopback dev server; a generic
  tree walk; a navigation framework taken from Factorio Access, Tangledeep Access and Civ-V-Access; mouse-click
  synthesis for activation. Nine planning documents described these.
- Left open: capturing and suppressing keys (the top risk), whether the game updates while unfocused, the base
  widget layout, a version canary.

## 2026-11-18: restructure, and first read of the Mac build

- Development moved to the Mac because the Mac build is not stripped. The folder was put under git: the first commit
  is the exploratory work as found (without the 8 MB RTTI map and the built DLL, both generated files), the second
  is this restructure, modelled on Grimdark (`../gdaccess`).
- Retired the nine planning documents, the roadmap included: they were written for a stripped binary. What is still
  worth carrying is one short file, docs/design-notes.md. The Windows prototype source moved to
  `src/win/proxy_prototype.cpp`, its scripts to `tools/win/`, its two Python tools to `tools/win_*.py` (paths made
  relocatable; not rerun, there is no Windows exe on this machine).
- Wrote the Mac recon tools and ran each against the installed game (1.21.0, arm64 slice): `gamepath.py`, `macho.py`,
  `sym.py` (2,488,000 symbols dumped in about 8 seconds; 598,627 functions with source file and size), `disasm.py`,
  `vtable.py`, `xref.py`.
- Read statically, recorded in docs/re_mac_binary.md: the build's identity; that the binary is ad-hoc signed with no
  hardened runtime while the launcher is hardened; SDL 2.26.5 linked statically, and the chain from `SDL_PollEvent`
  to `CPdxGuiContext::HandleInput`; the frame entry `CApplication::Update(double)`; Vulkan through MoltenVK; the
  named GUI toolkit; first member offsets of `CPdxGuiWidget` and `CPdxGuiTextWidget`; traps (folded identical
  functions, chained-fixup pointers, slow `llvm-objdump`).
- Noted that the Mac and June Windows offsets for the same members differ (text +0x428 against +0x390), as the
  different C++ libraries predict; docs/platforms.md is the plan for carrying facts across. Untested against a
  Windows 1.21.0 exe.
- Not done: the game was not launched (it has never run on this Mac; the user folder does not exist yet). Nothing
  about the running process is verified, starting with whether an injected library loads at all.
