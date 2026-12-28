# Making and absorbing waves

## Why

The free surface can carry waves, but nothing makes them, and the walls of a tank reflect them. A
floating body needs a steady incoming wave, and the waves it sends out must leave.

## What Changes

- `physics/waves.hpp`: Stokes waves of first and second order, irregular seas as a sum of linear
  waves, and still water. Each gives elevation, velocity and pressure.
- `boundary/relaxation_zone.hpp`: bands along the sides of a tank in which the water is pulled
  towards a given wave.
- `FreeSurfaceFlow::relax` and `addWater`, used by the zones.
- `WindTunnel3D::setInflow`: a velocity that varies in space and time.

## Non-goals

- Waves at an angle to the tank, wave paddles, and higher-order or cnoidal waves.
