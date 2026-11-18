# Third-party code

- doctest: `doctest/doctest.h`, single header, MIT licence. Unit tests only; never shipped.
- Grimdark (Austin Hicks, `../gdaccess`): the engine-free UI core in `src/core/` and its tests in `tests/` began as
  copies of Grimdark's `src/core` and `tests` at its commit a024422 (release 0.6.0), taken with the author's
  permission. zlib licence: `grimdark-LICENSE.txt`. The copies are ALTERED versions (namespace, localized wording,
  behaviour brought back to wotr-access where Grimdark differed); `src/core/README.md` lists what changed.
- wotr-access (Bradley Renshaw, `../wotr-access`): the design the core implements, and the source of the parts
  ported from its C# directly (the tooltip reader, tables, the control library). Used with the author's permission.
  zlib licence: `wotr-access-LICENSE.txt`.
