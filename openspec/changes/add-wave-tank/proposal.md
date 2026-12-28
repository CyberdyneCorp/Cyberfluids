# Wave tank solver

## Why

The free surface, waves, zones and moving body are separate parts in lattice units. Using them
together takes care: units, coordinates, symmetry, start-up order and restarts.

## What Changes

- `solver/wave_tank3d.hpp`: `WaveTank3D`, in SI units, with waves, relaxation zones, one body and an
  optional symmetry plane.
- C interface `cf_wave_tank_*`, and `WaveTank` in Python and Swift.
- Checkpoints that hold the full state of the tank, not only populations.
- VTK output of part of the tank, every few cells, with real positions.

## Non-goals

- Rust binding, studio page and GPU backends.
