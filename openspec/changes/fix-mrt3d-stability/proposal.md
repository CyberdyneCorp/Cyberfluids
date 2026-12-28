# Stable D3Q19 MRT collision at low viscosity

## Why

With the D3Q19 MRT collision, noise grew in water at rest once the viscosity was below about 1e-3 in
lattice units. In a wave tank, still water broke up within seconds and the force on a fixed hull rose
by a third or more. The turbulence model did not prevent it.

## What Changes

- The moment basis is orthogonal under the lattice weights, instead of without them. Only the energy,
  energy flux and fourth-order stress moments change. The shear viscosity and the default rates stay
  the same.
- Results of D3Q19 MRT runs change slightly, except when all rates equal `omega`.
