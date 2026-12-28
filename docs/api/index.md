# API

The engine is a C++20 header library. A C interface, built as the shared library `cyberfluids_c`,
makes it available to other languages.

| Language | Solvers | Notes |
|---|---|---|
| [C++](cpp.md) | All | Full control: own dynamics, boundaries and solvers |
| [Python](python.md) | 2D cavity, wind tunnel | Fields as NumPy arrays |
| [Rust](rust.md) | All but the 3D channel | One interface for all solvers |
| [Swift](swift.md) | 2D cavity, wind tunnel | macOS |
| [C](c.md) | All but the 3D channel | Basis for bindings to other languages |

Conventions shared by all of them:

- Quantities are in [lattice units](../parameters.md).
- Coordinates start at 0. In 2D, *y* points up. In 3D cavities, *z* does.
- Fields are stored with the last coordinate varying fastest.
- A simulation must not be used from two threads at once.
