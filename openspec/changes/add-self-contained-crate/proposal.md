# Self-contained Rust crate

## Why

The Rust binding only links to a library that the user has built with CMake, so other
projects cannot use it without installing the engine first.

## What Changes

- `scripts/package_crate.sh` assembles a crate with the C++ sources of the engine and the pinned NumPP.
- `build.rs` compiles them into a static library. It needs a C++20 compiler, but no CMake or network.
- Inside the repository, and with `CYBERFLUIDS_LIB_DIR`, the binding still links to the built library.
- CI assembles and tests the crate on Linux and macOS.

## Non-goals

- Publishing on crates.io.
- GPU backends and mesh import in the bundled engine, and a Rust binding for the wave tank.
