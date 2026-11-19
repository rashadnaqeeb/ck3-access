---
paths:
  - "tools/**"
  - "pyproject.toml"
---

# Writing the tools

- Python runs as `uv run tools/<script>.py`; the root `pyproject.toml` declares the dependencies (capstone, numpy,
  pefile). Add one there, never as `--with`.
- Never name a tool after a standard-library module (`dis.py` shadows Python's `dis`).
- All tool addresses are the file's preferred addresses (image base 0x100000000); at run time add the image slide.
- Nothing a tool derives from Paradox's files (symbol dumps, disassembly, RTTI maps, parsed .gui data) is written
  into the repo: it goes under `build/`, which is gitignored.
- What the tools are and how to use them: the `dev-loop` skill (the client, the walk, DLC switching) and the
  `binary-research` skill (the static analysis tools).
