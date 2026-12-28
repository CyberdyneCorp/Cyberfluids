# A rigid body moved by the water

## Why

A buoy moves with the waves and changes them. Obstacles in the library are fixed.

## What Changes

- `physics/rigid_body.hpp`: `RigidBody` (mass, inertia, free motions) and `RigidState` (position,
  orientation, velocities), advanced by a force and torque.
- `boundary/moving_body.hpp`: `MovingBody`, which couples a rigid body to `FreeSurfaceFlow` in both
  directions.
- `FreeSurfaceFlow`: a hook between streaming and cell conversion, and an account of displaced water.

## Non-goals

- Several bodies, contact with walls, mooring lines and flexible bodies.
