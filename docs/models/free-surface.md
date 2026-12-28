# Free surface

Water with a surface: waves, sloshing, dam breaks. Only the water is simulated. Air is so much
lighter that it just sets the pressure at the surface.

The C++ class is `FreeSurfaceFlow`. Bindings and the studio do not have it yet.

## Example

A column of water collapses in a channel. The program prints how far the front has moved.

```cpp
#include <array>
#include <cstdio>
#include <cyberfluids/core/descriptors.hpp>
#include <cyberfluids/dynamics/smagorinsky.hpp>
#include <cyberfluids/timestep/free_surface.hpp>

int main() {
    using namespace cyberfluids;
    using D = descriptors::D3Q19;
    using Water = SmagorinskyMRTdynamics3D<double, D>;
    using boundary::Side;

    const double gravity = 1e-4, viscosity = 1e-4;
    const boundary::Domain channel{{100, 4, 24},
                                   {Side::FreeSlip, Side::Periodic, Side::FreeSlip},
                                   {Side::FreeSlip, Side::Periodic, Side::FreeSlip}};
    FreeSurfaceFlow<Water, D> flow(channel,
                                   Water(1 / (3 * viscosity + 0.5), {0, 0, -gravity}));
    flow.initialize([](auto x, auto, auto z) { return x < 20 && z < 20 ? 1.0 : 0.0; },
                    [](auto, auto, auto) { return 1.0; },
                    [](auto, auto, auto) { return std::array<double, 3>{}; });

    for (int block = 0; block <= 5; ++block) {
        int front = 0;
        for (int x = 0; x < 100; ++x)
            if (flow.columnHeight(x, 0) > 0) front = x + 1;
        std::printf("step %4d: front at %d cells\n", 200 * block, front);
        for (int s = 0; s < 200; ++s) flow.step();
    }
}
```

## Setting up a case

`initialize` takes three functions of the cell position:

| Function | Meaning |
|---|---|
| `fillAt` | filled fraction of the cell: 0 is air, 1 is water |
| `densityAt` | density, which sets the pressure |
| `velocityAt` | velocity |

- **Still water:** use `depth - z` as the fill (values outside 0 to 1 are clipped) and
  `1 + 3 * gravity * d` as the density, where `d` is the depth of the cell centre. Starting from a
  constant density sends pressure waves through the tank.
- **Obstacles:** mark cells as `CellFlag::Solid` with `flow.surface().flags.set(...)` before calling
  `initialize`. They act as no-slip walls.
- **Sides:** each side of the box is `NoSlip`, `FreeSlip` or `Periodic`.

## Reading results

| Call | Result |
|---|---|
| `columnHeight(x, y)` | height of water above a floor cell |
| `velocity(c)`, `density(c)` | state of cell `c`; velocity is 0 in air |
| `surface().fill`, `surface().flags` | filled fraction and cell type |
| `totalMass()` | mass of water, constant to rounding error |

## Accuracy

| Test | Difference |
|---|---|
| Still water, 10,000 steps: surface position | under 0.05 cells |
| Still water: pressure | under 0.5% |
| Period of a standing wave, 64 cells long | 0.2% |
| Front of a dam break against [Palabos](../oracle-validation.md#dam-break-implemented) | 2.6% |
| Front of a dam break against [Martin & Moyce (1952)](https://doi.org/10.1098/rsta.1952.0006) | 6% |

- **Use at least 60 cells per wavelength,** and several cells per wave height. A wave of height 1.5
  cells above the mean lost about 1.6% of its amplitude per period at 64 cells per wavelength.
- **On no-slip walls, water leaves a thin film** and a moving front sticks. Both depend on the grid.
  Use free-slip walls when the wall layer does not matter.

## Limits

- No surface tension, so drops and ripples smaller than a few centimetres are not realistic.
- Air pockets keep constant pressure: trapped air does not push back.
- CPU only for now.

How it works is described in the [design notes](https://github.com/CyberdyneCorp/Cyberfluids/blob/main/openspec/changes/add-free-surface/design.md).
