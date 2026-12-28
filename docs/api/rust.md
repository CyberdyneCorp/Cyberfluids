# Rust

The crate is not on crates.io. Assemble it from a clone of the repository:

```bash
scripts/package_crate.sh ../cyberfluids-crate
```

and depend on that folder:

```toml
[dependencies]
cyberfluids = { path = "../cyberfluids-crate" }
```

The assembled crate contains the C++ engine and compiles it, which needs a compiler with C++20 support. On
Linux, install the TBB headers (`libtbb-dev` on Debian and Ubuntu) to use all cores.

## GPU and mesh import

The bundled engine runs on the CPU and has no mesh import. To get those, [build the
library](../getting-started.md) with the options you need and set `CYBERFLUIDS_LIB_DIR` to its folder. For
your program to find the library when it runs, pass the folder on in your `build.rs`:

```rust
// build.rs
fn main() {
    if let Ok(dir) = std::env::var("DEP_CYBERFLUIDS_C_LIB_DIR") {
        println!("cargo:rustc-link-arg=-Wl,-rpath,{dir}");
    }
}
```

This also applies if you depend on `bindings/rust` directly, by path or Git.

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
