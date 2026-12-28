# cyberfluids

Fluid simulation in 2D and 3D with the Lattice Boltzmann method: a safe Rust binding to
[Cyberfluids](https://github.com/CyberdyneCorp/Cyberfluids), an engine written in C++20.

```rust
use cyberfluids::{Axis, Collision, Setup, Simulation};

fn main() -> Result<(), cyberfluids::Error> {
    let mut cavity = Simulation::new(&Setup::Cavity2D {
        nx: 128, ny: 128, omega: 1.0 / 0.6, lid_velocity: 0.05, collision: Collision::Bgk,
    })?;
    cavity.run(10_000)?;
    let speed = cavity.slice("speed", Axis::Z, 0)?;
    println!("speed at the centre: {}", speed.at(64, 64));
    Ok(())
}
```

It covers lid-driven cavities, channel flow, thermal convection, liquid and vapour, two-fluid mixtures,
porous media and wind tunnels. Results can be written for ParaView.

## Requirements

- A compiler with C++20 support. The crate contains the C++ sources and compiles them for you.
- On Linux, the TBB headers (`libtbb-dev` on Debian and Ubuntu) to use all cores. Without them,
  simulations run on one core. On macOS they always run on one core.

Tested on Linux and macOS. Windows is untested.

## GPU and mesh import

The bundled engine runs on the CPU and has no mesh import. For those, build `libcyberfluids_c` yourself
with the options you need and set `CYBERFLUIDS_LIB_DIR` to its folder. See the
[documentation](https://cyberdynecorp.github.io/Cyberfluids/api/rust/).

The wave tank with a floating body is not available from Rust yet. Use C++, C, Python or Swift.

## License

MIT, including the bundled [NumPP](https://github.com/CyberdyneCorp/NumPP).
