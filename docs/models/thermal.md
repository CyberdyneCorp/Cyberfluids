# Thermal convection

A layer of fluid heated from below and cooled from above. Warm fluid rises and cold fluid sinks, but
only once buoyancy overcomes friction. Below a critical Rayleigh number of about 1708 the fluid stays
still and heat only conducts. Above it, rolls form.

![Convection rolls at Ra = 10,000](../images/studio/convection.webp)

```cpp
#include <cstdio>
#include <cyberfluids/solver/rayleigh_benard.hpp>

int main() {
    auto cell = cyberfluids::solver::RayleighBenard2D<>::fromDimensionless(
        /*nx=*/100, /*ny=*/50, /*Ra=*/10'000, /*Pr=*/1, /*Uf=*/0.1);
    cell.perturbTemperature(0.01);  // without a disturbance, nothing starts to move
    cell.run(10'000);
    std::printf("kinetic energy %g\n", cell.avgKineticEnergy());
    cell.writeVtk("convection.vtk");
}
```

## Model

The fluid (D2Q9) and the temperature (D2Q5) live on separate lattices that affect each other: the
flow carries the temperature, and the temperature pushes the fluid up or down. Density changes enter
only through this force (the Boussinesq approximation). The sides are periodic.

| Parameter | Meaning |
|---|---|
| `Ra` | Rayleigh number: buoyancy relative to friction and heat conduction |
| `Pr` | Prandtl number: viscosity relative to heat conduction. About 0.7 for air, 7 for water |
| `Uf` | Speed of freely rising fluid, in lattice units. Keep it near 0.1 |

The [Rust](../api/rust.md) and [C](../api/c.md) interfaces also report the **Nusselt number**, the
heat carried relative to conduction alone. It is 1 for a fluid at rest.

**Validation.** At Ra = 700 a disturbance dies out and the Nusselt number stays at 1. At Ra = 10,000
rolls form and it exceeds 1.5.
