# Floating bodies

A rigid body in water with a [free surface](free-surface.md). The water pushes the body, and the body
pushes the water.

## Example

A cylinder is released two cells above the height at which it floats. The program prints its height
as it bobs.

```cpp
#include <algorithm>
#include <array>
#include <cstdio>
#include <numbers>
#include <cyberfluids/boundary/moving_body.hpp>
#include <cyberfluids/core/descriptors.hpp>
#include <cyberfluids/dynamics/smagorinsky.hpp>
#include <cyberfluids/geometry/voxel_field.hpp>
#include <cyberfluids/timestep/free_surface.hpp>

int main() {
    using namespace cyberfluids;
    using D = descriptors::D3Q19;
    using Water = SmagorinskyMRTdynamics3D<double, D>;
    using boundary::Side;
    using physics::Dof;

    const double gravity = 2e-4, viscosity = 1e-3, level = 18;
    const double radius = 6, halfLength = 7, draft = 8;

    const boundary::Domain tank{{36, 36, 34},
                                {Side::FreeSlip, Side::FreeSlip, Side::FreeSlip},
                                {Side::FreeSlip, Side::FreeSlip, Side::FreeSlip}};
    FreeSurfaceFlow<Water, D> flow(tank, Water(1 / (3 * viscosity + 0.5), {0, 0, -gravity}));

    // The shape, sampled every half cell about its centre of mass.
    const auto shape = geometry::voxelizeImplicit(
        41, 41, 41, 0.5, {-10, -10, -10}, geometry::Cylinder{2, {0, 0, 0}, radius, halfLength});
    const double mass = std::numbers::pi * radius * radius * draft;  // of the water it displaces
    const double restingHeight = level - 0.5 - draft + halfLength;

    boundary::MovingBody body(
        shape, physics::RigidBody({.mass = mass, .free = Dof::X | Dof::Y | Dof::Z}),
        {.position = {17.5, 17.5, restingHeight + 2}});

    body.place(flow);  // before initialize
    flow.initialize(
        [&](auto, auto, auto z) { return level - z; },
        [&](auto, auto, auto z) { return 1 + 3 * gravity * std::max(0.0, level - z - 0.5); },
        [](auto, auto, auto) { return std::array<double, 3>{}; });

    const physics::Wrench weight{.force = {0, 0, -mass * gravity}};
    for (int step = 1; step <= 2000; ++step) {
        body.step(flow, weight);
        if (step % 250 == 0)
            std::printf("step %4d: %+.2f cells\n", step,
                        body.state().position[2] - restingHeight);
    }
}
```

`body.step` replaces `flow.step`: it advances the water and the body together.

## Setting up a body

- **Coordinates** are in cells, and the centre of cell (x, y, z) is at (x, y, z). A surface at height
  `level` above the floor therefore lies at `z = level - 0.5`.
- **Shape:** any `VoxelField` with lengths in cells and its origin at the centre of mass, from a
  primitive or an [imported mesh](wind-tunnel.md#importing-a-mesh). Sample it at least every half
  cell, and let it extend two cells beyond the body.
- **Free motions:** `Dof` lists them. The others keep the velocity set in `state()`, so
  `Dof::None` with a velocity gives a towed body.
- **Outside forces:** the second argument of `step`. Weight belongs here, as do springs and moorings.
  Torques are about the centre of mass.
- **Symmetry:** a body can sit across a free-slip side, with half of it outside the tank. Give it half
  its mass and half the outside forces, and lock the motions that would break the symmetry.

`body.waterForce()` is the force of the water in the last step, including buoyancy.

## Stability

The body reacts to the force of the previous steps. This works while `body.couplingRatio(area)` is
well below 1, where `area` is the largest cross-section in the water. Light, wide bodies on coarse
grids are the difficult case.

Keep the speed of the body below about 0.1 cells per step.

## Accuracy

| Test | Difference |
|---|---|
| Towed sphere against the same sphere in a stream | under 1% |
| Peak speed of a settling sphere, [ten Cate et al. (2002)](https://doi.org/10.1063/1.1512918) | 2% at 12 cells across, 4% at 8 |
| Buoyancy of a cylinder 12 cells wide | 0.8% |
| Draft of a floating cylinder | 0.05 cells |

The water keeps its total mass exactly. A small part, 0.3% in the tests, can be in transit between a
moving hull and the surface; `flow.surface().displaced` shows how much.
