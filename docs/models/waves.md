# Waves

Waves on a [free surface](free-surface.md): zones along the sides of a tank make them, and absorb
those that come back.

## Example

A tank 176 m long with water 13.6 m deep. The left zone makes a wave 1.4 m high with a period of 7 s.
The right zone absorbs it. The program prints the surface in the middle of the tank.

```cpp
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cyberfluids/boundary/relaxation_zone.hpp>
#include <cyberfluids/core/descriptors.hpp>
#include <cyberfluids/core/units.hpp>
#include <cyberfluids/dynamics/smagorinsky.hpp>
#include <cyberfluids/physics/waves.hpp>
#include <cyberfluids/timestep/free_surface.hpp>

int main() {
    using namespace cyberfluids;
    using D = descriptors::D3Q19;
    using Water = SmagorinskyMRTdynamics3D<double, D>;
    using boundary::Side;

    const Units units{.dx = 0.8, .dt = 0.004, .rho = 1025};
    const double level = units.toLength(13.6), gravity = units.toAcceleration(9.81);
    const double zone = units.toLength(44), viscosity = 1e-4;

    const boundary::Domain tank{{220, 1, 24},
                                {Side::FreeSlip, Side::Periodic, Side::FreeSlip},
                                {Side::FreeSlip, Side::Periodic, Side::FreeSlip}};
    FreeSurfaceFlow<Water, D> flow(tank, Water(1 / (3 * viscosity + 0.5), {0, 0, -gravity}));

    const physics::StokesWave wave({.height = units.toLength(1.4),
                                    .period = units.toTime(7),
                                    .depth = level,
                                    .gravity = gravity,
                                    .ramp = units.toTime(7)});
    const physics::StillWater still{gravity};
    const boundary::RelaxationZones maker(tank, {{0, false, zone}}, 4 * units.dt);
    const boundary::RelaxationZones absorber(tank, {{0, true, zone}}, 2 * units.dt);

    flow.initialize(
        [&](auto, auto, auto z) { return level - z; },
        [&](auto, auto, auto z) { return 1 + 3 * gravity * std::max(0.0, level - z - 0.5); },
        [](auto, auto, auto) { return std::array<double, 3>{}; });

    for (int step = 1; step <= 7000; ++step) {
        flow.step();
        maker.apply(flow, wave, level, step);
        absorber.apply(flow, still, level, step);
        if (step % 500 == 0)
            std::printf("%4.0f s: %+.2f m\n", units.fromTime(step),
                        units.fromLength(flow.columnHeight(110, 0) - level));
    }
}
```

## Waves

| Class | Wave |
|---|---|
| `StokesWave` | regular wave, `order` 1 (linear) or 2 (default) |
| `IrregularSea` | sum of linear waves, each with its own height, period and phase |
| `StillWater` | no wave: use it for a zone that only absorbs |

- Inputs can be in SI or in lattice units. The zones need lattice units: cells and steps.
- Waves travel towards +x. `ramp` lets them grow gradually, for a tank that starts at rest.
- To start with the wave already in the tank, pass its `elevation` and `at` to `initialize`.

## Zones

A `Band` is an axis (0 for x, 1 for y), which end it lies at, and its length in cells. The rate is
the strength of the pull per step.

- **To make a wave:** a third of a wavelength is enough, at a rate of 4 per second.
- **To absorb one:** use at least half a wavelength, at a rate of 2 per second.

| Length of the absorbing zone | Reflected |
|---|---|
| a third of a wavelength | 9–12% |
| half | 2% |
| two thirds | 0.6% |

When a body stands in the tank, drive both ends towards the incoming wave. The zones then keep that
wave and absorb what the body sends out.

## Accuracy

For the wave in the example, driven at both ends for 3 periods, against second-order theory:

| Cell size | Height | Wavelength |
|---|---|---|
| 0.8 m | −0.3% | +0.2% |
| 0.4 m | −0.1% | +0.1% |
