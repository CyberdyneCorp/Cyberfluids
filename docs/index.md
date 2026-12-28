# Cyberfluids

Cyberfluids simulates fluids with the Lattice Boltzmann method. It is written in C++20, runs on
the CPU and on GPUs, and can be used from C++, Python, Rust, Swift and C.

![Flow past a sphere in Cyberfluids Studio](images/studio/wind-tunnel.webp)

=== "Python"

    ```python
    import cyberfluids as cf

    cavity = cf.Cavity2D(128, 128, omega=1 / 0.6, lid_velocity=0.05)
    cavity.run(10_000)
    print(cavity.velocity().shape)  # (128, 128, 2)
    ```

=== "C++"

    ```cpp
    #include <cstdio>
    #include <cyberfluids/solver/lid_driven_cavity.hpp>

    int main() {
        cyberfluids::solver::LidDrivenCavity2D<> cavity(128, 128, /*omega=*/1 / 0.6,
                                                        /*lidVelocity=*/0.05);
        cavity.run(10'000);
        const auto u = cavity.velocity(64, 64);
        std::printf("%g %g\n", u[0], u[1]);
    }
    ```

=== "Rust"

    ```rust
    use cyberfluids::{Axis, Collision, Setup, Simulation};

    fn main() -> Result<(), cyberfluids::Error> {
        let mut cavity = Simulation::new(&Setup::Cavity2D {
            nx: 128, ny: 128, omega: 1.0 / 0.6, lid_velocity: 0.05, collision: Collision::Bgk,
        })?;
        cavity.run(10_000)?;
        println!("{}", cavity.slice("speed", Axis::Z, 0)?.at(64, 64));
        Ok(())
    }
    ```

## Where to go

<div class="grid cards" markdown>

- :material-download: **[Getting started](getting-started.md)**

    Build the library and run a first simulation.

- :material-monitor-dashboard: **[Studio](studio.md)**

    Try every solver interactively, and check the results against known solutions.

- :material-book-open-variant: **[The method](method.md)**

    How a Lattice Boltzmann simulation works, and [how to choose its parameters](parameters.md).

- :material-code-braces: **[API](api/index.md)**

    The interface in each language.

</div>

## What it can simulate

| | Model | Checked against |
|---|---|---|
| [Cavity and channel flow](models/flow.md) | Incompressible flow in 2D and 3D | Palabos; analytic parabola |
| [Wind tunnel](models/wind-tunnel.md) | Flow past a sphere or an imported STL mesh | No-slip, wake; CPU against GPU |
| [Thermal convection](models/thermal.md) | Buoyant flow between a hot and a cold plate | Critical Rayleigh number |
| [Multiphase fluids](models/multiphase.md) | Liquid and vapour; two immiscible fluids | Laplace's law; critical coupling |
| [Porous media](models/porous.md) | Flow through a partly solid medium | Darcy's law |

!!! note "Status: alpha"
    The version is 0.1.0. Interfaces may still change between minor versions. See the
    [feature list](features.md) and the
    [changelog](https://github.com/CyberdyneCorp/Cyberfluids/blob/main/CHANGELOG.md).
