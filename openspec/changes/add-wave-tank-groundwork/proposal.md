# Groundwork for the wave tank

## Why

Issue #12 asks for sea waves moving a floating body. Every later step (hull forces, LES, free
surface, waves, moving body) needs the same small pieces first: physical units, a cell
classification, a free-slip plane, and geometry sampled at the tank's own cell size.

## What Changes

- `core/units.hpp`: `Units{dx, dt, rho}` converts between SI and lattice units, and reports Mach,
  `tau` and the density rise caused by gravity over the water depth.
- `core/flags.hpp`: `CellFlag` (`Gas`, `Interface`, `Fluid`, `Solid`, `Body`) and `FlagField`, one
  byte per cell.
- `boundary/free_slip.hpp`: specular reflection at halfway planes, on faces and on the edges where
  two such planes meet.
- `loadAndVoxelize(path, VoxelSize{spacing, pad})`: voxelize a mesh at a given cell size.
- `Cylinder` and `RevolvedProfile` primitives beside `Sphere` and `Slab`.

## Non-goals

- The other steps of issue #12, which follow as their own changes.
- Using units or flags in the existing solvers; their interfaces stay in lattice units.
- Free slip on curved or tilted walls.
