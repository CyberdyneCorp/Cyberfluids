# Models

Each solver is a class that owns its grid, boundaries and collision model. Create it, call `run`,
and read the fields.

| Solver | C++ class | Python | Rust | Swift |
|---|---|:-:|:-:|:-:|
| [2D cavity](flow.md#lid-driven-cavity) | `LidDrivenCavity2D` | yes | yes | yes |
| [3D cavity](flow.md#lid-driven-cavity) | `LidDrivenCavity3D` | | yes | |
| [2D channel](flow.md#channel-flow) | `PoiseuilleChannel2D` | | yes | |
| [3D channel](flow.md#channel-flow) | `PoiseuilleChannel3D` | | | |
| [Wind tunnel](wind-tunnel.md) | `WindTunnel3D` | yes | yes | yes |
| [Thermal convection](thermal.md) | `RayleighBenard2D` | | yes | |
| [Liquid and vapour](multiphase.md#liquid-and-vapour) | `ShanChen2D` | | yes | |
| [Two fluids](multiphase.md#two-immiscible-fluids) | `MultiComponentShanChen2D` | | yes | |
| [Porous medium](porous.md) | `PorousBox2D` | | yes | |
| [Wave tank](wave-tank.md) | `WaveTank3D` | yes | | yes |
| [Free surface](free-surface.md) | `FreeSurfaceFlow` | | | |

`FreeSurfaceFlow` is a building block rather than a solver class: it has `step` instead of `run`.

The [C interface](../api/c.md) offers the same solvers as Rust. The [studio](../studio.md) runs all
of them except the 3D channel and the free surface.
