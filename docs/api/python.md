# Python

```bash
pip install ./bindings/python
```

This compiles the library, so a C++20 compiler and CMake are needed. During development, use a library
you built yourself by setting `PYTHONPATH=bindings/python`, and `CYBERFLUIDS_LIBRARY` to its path if it
is not in `build/`.

## Cavity2D

`Cavity2D(nx, ny, omega, lid_velocity)` is a [lid-driven cavity](../models/flow.md#lid-driven-cavity).

| Member | Returns |
|---|---|
| `run(steps)`, `step()` | Advance the simulation |
| `velocity()` | Array of shape `(nx, ny, 2)` |
| `density()` | Array of shape `(nx, ny)` |
| `velocity_field()`, `density_field()`, `populations()` | [Views without copying](../output.md#fields-in-memory), for `np.from_dlpack` |
| `close()` | Release the memory. Also usable as a context manager. |

```python
import cyberfluids as cf
import numpy as np

with cf.Cavity2D(64, 64, omega=1.0, lid_velocity=0.1) as cavity:
    cavity.run(2_000)
    speed = np.linalg.norm(cavity.velocity(), axis=-1)
    print(f"fastest cell: {speed.max():.3f}")
```

## WindTunnel

`WindTunnel(nx, ny, nz, omega, u_in)` is a [wind tunnel](../models/wind-tunnel.md), empty until you add
an obstacle.

| Member | Meaning |
|---|---|
| `WindTunnel.from_stl(path, resolution=32, u_in=0.05, omega=..., ...)` | Build a tunnel around a mesh |
| `WindTunnel.omega_for_reynolds(u_in, l_char, re)` | Relaxation rate for a Reynolds number |
| `set_sphere(cx, cy, cz, radius)` | Add a sphere |
| `run(steps)` | Advance the simulation |
| `velocity()` | Array of shape `(nx, ny, nz, 3)` |
| `solid()` | Solid fraction, shape `(nx, ny, nz)` |
| `write_vtk(path)` | Write a file for ParaView |

`has_geometry()` tells whether meshes can be loaded, `version()` gives the version of the engine, and
`library_path()` the file it was loaded from.

## WaveTank

`WaveTank(size, depth, dx, dt, *, symmetry_y=False, ...)` is a [wave tank](../models/wave-tank.md) in
SI units.

| Member | Purpose |
|---|---|
| `set_waves(height, period, order=2, ramp=0, developed=False)` | Regular wave |
| `set_irregular_waves(heights, periods, phases)` | Sum of linear waves |
| `set_zones(ends, side=0, rate=4)` | Bands that make and absorb waves |
| `add_body(mass=, position=, profile= or mesh=, inertia=, free=)` | The body |
| `set_external_force(function)` | Force on the body besides water and weight |
| `run(seconds, record_every=None)` | Advance, and return a list of `BodyState` |
| `body`, `time`, `shape`, `water_mass`, `warning` | Current state |
| `surface_height()` | Water height, shape `(nx, ny)` |
| `write_vtk`, `save_checkpoint`, `load_checkpoint` | Files |
