# Output and checkpoints

## VTK files

Fields can be written as legacy VTK files, which [ParaView](https://www.paraview.org) opens directly.

| Interface | Call | Contents |
|---|---|---|
| C++ | `tunnel.writeVtk(path)`, `cell.writeVtk(path)` | The solver's main fields |
| C++ | `io::VtkStructuredWriter` | Any fields you add |
| Python | `tunnel.write_vtk(path)` | Velocity, speed, solid |
| Rust, C | `sim.write_vtk(path)`, `cf_sim_write_vtk` | All fields of any solver |
| Studio | *Files → VTK* | All fields of any solver |

In ParaView, use *Slice* coloured by `speed` for a first look, *Stream Tracer* on `velocity` for
streamlines, and *Contour* on `solid` at 0.5 to show the obstacle.

## Fields in memory

Python returns NumPy arrays. `velocity()` and `density()` copy. `velocity_field()`, `density_field()`
and `populations()` share memory with the engine through DLPack:

```python
import cyberfluids as cf
import numpy as np

cavity = cf.Cavity2D(64, 64, omega=1.0, lid_velocity=0.05)
cavity.run(100)
u = np.from_dlpack(cavity.velocity_field())  # no copy
print(u.shape)
```

A step replaces the population buffer, so fetch `populations()` again after stepping.

## Checkpoints

A checkpoint stores the populations as a NumPy `.npy` file. Restoring it into a solver with the same
parameters continues the run exactly, bit for bit.

=== "C++"

    ```cpp
    #include <cyberfluids/io/checkpoint.hpp>
    #include <cyberfluids/solver/lid_driven_cavity.hpp>

    int main() {
        cyberfluids::solver::LidDrivenCavity2D<> first(64, 64, 1.0, 0.05), second(64, 64, 1.0, 0.05);
        first.run(100);
        cyberfluids::io::saveCheckpoint("cavity.npy", first.lattice());
        cyberfluids::io::loadCheckpoint("cavity.npy", second.lattice());
        second.run(100);  // same state as 200 steps of the first
    }
    ```

=== "Rust"

    ```rust
    use cyberfluids::{Collision, Setup, Simulation};

    fn main() -> Result<(), cyberfluids::Error> {
        let setup = Setup::Cavity2D {
            nx: 64, ny: 64, omega: 1.0, lid_velocity: 0.05, collision: Collision::Bgk,
        };
        let mut first = Simulation::new(&setup)?;
        first.run(100)?;
        first.save_checkpoint("cavity.npy")?;

        let mut second = Simulation::new(&setup)?;
        second.load_checkpoint("cavity.npy")
    }
    ```

The file holds neither the parameters nor the step count. Loading into a grid of a different shape
fails. Thermal convection, two-fluid mixtures and wind tunnels on a GPU cannot be checkpointed through
Rust, C or the studio.

A [wave tank](models/wave-tank.md) has more state than its populations, so it saves a `.npz` file with
its own `save_checkpoint`.
