# Cyberfluids language bindings

Python, Rust and Swift bindings, all thin wrappers over the same **C ABI**
(`include/cyberfluids/capi.h`, built as the shared library `cyberfluids_c`). See
[`../openspec/specs/language-bindings/spec.md`](../openspec/specs/language-bindings/spec.md).

Build the C ABI library first:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --target cyberfluids_c -j
# -> build/libcyberfluids_c.dylib (or .so)
```

## Python (ctypes + NumPy)

Pure-Python `ctypes` wrapper; macroscopic fields are returned as NumPy arrays that mirror
the NumPP-backed C++ fields.

```python
import cyberfluids as cf          # PYTHONPATH=bindings/python
cav = cf.Cavity2D(128, 128, omega=1.0, lid_velocity=0.1)
cav.run(20000)
u = cav.velocity()                # np.ndarray, shape (128, 128, 2)
rho = cav.density()               # np.ndarray, shape (128, 128)
```

The library is located via `$CYBERFLUIDS_LIBRARY`, then the repo `build/` tree, then the
system loader. Install the package with `pip install bindings/python` (runtime still needs
the built `cyberfluids_c` library on one of those paths).

## Rust

A safe crate that drives every solver through one `Simulation` type. From crates.io (`cargo add
cyberfluids`) it compiles the C++ sources it contains. In this repository it links to `libcyberfluids_c`
in `build/`, or in `CYBERFLUIDS_LIB_DIR` if set. `scripts/package_crate.sh` assembles the crate that is
published.

```rust
use cyberfluids::{Axis, Collision, Setup, Simulation};

let mut cavity = Simulation::new(&Setup::Cavity2D {
    nx: 128, ny: 128, omega: 1.0, lid_velocity: 0.1, collision: Collision::Bgk,
})?;
cavity.run(20_000)?;
let speed = cavity.slice("speed", Axis::Z, 0)?;
```

Run its tests with `cargo test --manifest-path bindings/rust/Cargo.toml`. The
[studio](../docs/studio.md) in `gui/` is built on it.

## Swift (SwiftPM)

`Cyberfluids` module wrapping the C ABI via a system-library target. Build/run needs the C
header include path and the library search + rpath:

```bash
swift run --package-path bindings/swift \
  -Xcc -I"$PWD/include" \
  -Xlinker -L"$PWD/build" \
  -Xlinker -rpath -Xlinker "$PWD/build" \
  -Xlinker -rpath -Xlinker "$PWD/.deps/lib" \
  cavity-demo
```

```swift
import Cyberfluids
let cav = Cavity2D(nx: 128, ny: 128, omega: 1.0, lidVelocity: 0.1)!
cav.run(steps: 20000)
let u = cav.velocity()            // [Double], length nx*ny*2, row-major
```

## Smoke tests

The Python and Swift tests are registered with CTest (when the toolchains are present) and build+run a cavity,
read the velocity field, and assert the lid-driven flow is physical:

```bash
ctest --test-dir build -R "python_binding|swift_binding" --output-on-failure
```
