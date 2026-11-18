# The engine-free core

Nothing in this folder may include a game type or a platform header. It builds on the Mac and on Windows and is
covered by `tests/` (`cmake --build build/mac --target check`).

Origin: copied from Grimdark's `src/core` (Austin Hicks, zlib licence, `third_party/grimdark-LICENSE.txt`), which is
itself a C++ port of wotr-access's UI model (Bradley Renshaw, zlib licence, `third_party/wotr-access-LICENSE.txt`).
These files are altered versions of both. wotr-access's behaviour is the spec.

Changes from Grimdark's files are listed here as they are made.

- Namespace `gd::core` became `ck3::core`.
