# Turbulence model for low viscosity

## Why

Real water on the grids of issue #12 gives `tau - 0.5` of about 1e-7. No collision model is stable
there without extra dissipation. A Smagorinsky eddy viscosity supplies it where the flow is sheared
and leaves smooth waves almost untouched.

## What Changes

- `dynamics/smagorinsky.hpp`: `SmagorinskyMRTdynamics3D`, D3Q19 MRT with a uniform force and a
  relaxation rate computed in each cell from its own non-equilibrium stress.
- `ForcedMRTdynamics3D::collideWith`: the existing collision with the shear rate supplied per cell.
  Results of `ForcedMRTdynamics3D` do not change.

## Non-goals

- Wall damping of the eddy viscosity, and dynamic or WALE models.
- LES for D2Q9, for the other collision models, and on GPUs.
