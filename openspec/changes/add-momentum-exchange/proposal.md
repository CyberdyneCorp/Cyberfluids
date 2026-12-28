# Force and torque on a body

## Why

Issue #12 needs the force water puts on a hull. The boundary-conditions spec already requires a
momentum-exchange force on obstacles, and the roadmap lists drag and lift for the wind tunnel, but
nothing computes them.

## What Changes

- `boundary/momentum_exchange.hpp`: force and torque about a point, summed over every link between
  fluid and body, in the Galilean-invariant form of Wen et al. (2014).
- Interpolated bounce-back (Bouzidi et al. 2001) for walls that do not lie halfway along a link.
- `physics::Wrench`: a force with its torque.
- `WindTunnel3D::obstacleForce()`: drag, lift, side force and torque.
- The test harness treats NaN as a failure. It used to pass `CF_CHECK_CLOSE`.

## Non-goals

- Moving bodies; the force accepts a wall velocity, but nothing moves yet.
- Interpolated walls in `WindTunnel3D`, which keeps its solid-fraction obstacle.
- Forces in the GPU wind tunnels and in the C, Python, Rust and Swift interfaces.
