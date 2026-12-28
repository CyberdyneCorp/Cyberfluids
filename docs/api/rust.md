# Rust

The crate in `bindings/rust` is not on crates.io. Depend on it by path or Git:

```toml
[dependencies]
cyberfluids = { git = "https://github.com/CyberdyneCorp/Cyberfluids" }
```

It links to `libcyberfluids_c`, which you [build with CMake](../getting-started.md) first. The crate looks
in the repository's `build/` folder, or in `CYBERFLUIDS_LIB_DIR` if set. For your program to find the
library when it runs, pass the folder on in your `build.rs`:

```rust
// build.rs
fn main() {
    let dir = std::env::var("DEP_CYBERFLUIDS_C_LIB_DIR").unwrap();
    println!("cargo:rustc-link-arg=-Wl,-rpath,{dir}");
}
```

## Example

A `Setup` describes a scenario. `Simulation` then works the same way for all of them.

```rust
use cyberfluids::{Axis, Setup, Simulation};

fn main() -> Result<(), cyberfluids::Error> {
    let mut sim = Simulation::new(&Setup::RayleighBenard {
        nx: 40,
        ny: 20,
        rayleigh: 10_000.0,
        prandtl: 1.0,
        free_fall_velocity: 0.1,
        perturbation: 0.01,
    })?;
    sim.run(8_000)?;

    println!("fields: {:?}", sim.fields());
    for (name, value) in sim.diagnostics() {
        println!("{name}: {value:.4}");
    }
    let temperature = sim.slice("temperature", Axis::Z, 0)?;
    println!("in the middle: {:.3}", temperature.at(20, 10));
    Ok(())
}
```

## Simulation

| Method | Purpose |
|---|---|
| `new(&setup)` | Create a simulation; fails if the setup is invalid |
| `run(steps)`, `steps()` | Advance; count of steps so far |
| `dims()`, `is_3d()` | Grid size |
| `fields()` | Names of the fields that `slice` can read |
| `slice(field, axis, index)` | One plane of a field. For 2D, use `Axis::Z` and 0 |
| `diagnostics()`, `diagnostic(name)` | Totals such as mass, energy or Nusselt number |
| `profile()` | Values along a line, with the reference solution where there is one |
| `write_vtk(path)` | Write all fields |
| `save_checkpoint(path)`, `load_checkpoint(path)` | See [checkpoints](../output.md#checkpoints) |

`Backend::is_available()` and `geometry_available()` tell what the library supports. A `Simulation` can
be moved to another thread but not shared between threads.
