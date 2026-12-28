# Free surface

## Why

Waves need a water surface. Every model in the library fills its whole domain with fluid, and the
multiphase models give both phases similar densities, which water and air do not have.

## What Changes

- `core/free_surface.hpp`: `FreeSurface`, the cell flags, liquid mass and filled fraction.
- `timestep/free_surface.hpp`: `FreeSurfaceFlow`, a single-phase volume-of-fluid step for any D3Q19
  collision model with a uniform force.
- `boundary/domain_sides.hpp`: no-slip, free-slip or periodic for each side of a box.
- A Palabos dam-break reference and its generator.

## Non-goals

- Surface tension and contact angles, the motion of the air, and trapped air pressure.
- Generating and absorbing waves, moving bodies, bindings and GPUs: later steps of issue #12.
