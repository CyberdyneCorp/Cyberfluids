# C++

Every header, class and function is listed in the
**[class reference](https://cyberdynecorp.github.io/Cyberfluids/cpp/)**. This page shows how the pieces
fit together.

## Using the library

```cmake
find_package(Cyberfluids REQUIRED)
target_link_libraries(your_app PRIVATE Cyberfluids::core)
```

See [Getting started](../getting-started.md#use-cyberfluids-in-your-project) for how to install it.
Include the header of the [solver](../models/index.md) you need, for example
`cyberfluids/solver/wind_tunnel3d.hpp`.

Solvers share a pattern. The constructor takes the grid size, the relaxation rate and the driving
force or speed. `step()` and `run(steps)` advance the simulation, and accessors such as
`velocity(x, y)` read it. Template arguments choose the CPU backend and the number type, `double` by
default.

## Building your own solver

Four pieces make a simulation:

| Piece | Header | Role |
|---|---|---|
| Descriptor | `core/descriptors.hpp` | The velocity set, such as `descriptors::D2Q9` |
| Lattice | `core/lattice.hpp` | The grid of populations |
| Dynamics | `dynamics/*.hpp` | The collision model, assigned per region |
| Time step | `timestep/evolve.hpp` | `collideAndStream`, or `collide` and `streamPeriodic` |

This example follows a sound wave in a periodic box:

```cpp
#include <cmath>
#include <cstdio>
#include <memory>

#include <cyberfluids/core/descriptors.hpp>
#include <cyberfluids/core/lattice.hpp>
#include <cyberfluids/core/populations.hpp>
#include <cyberfluids/dynamics/bgk.hpp>
#include <cyberfluids/timestep/evolve.hpp>

using namespace cyberfluids;
using D = descriptors::D2Q9;
using Bgk = BGKdynamics<double, D>;

int main() {
    const int nx = 128, ny = 4;
    BlockLattice2D<double, D> lattice(nx, ny);
    PopulationField<double, D> scratch(lattice.ncells());

    auto dynamics = std::make_shared<Bgk>(/*omega=*/1.8);
    lattice.attributeDynamics(lattice.getBoundingBox(), dynamics);

    for (int x = 0; x < nx; ++x)
        for (int y = 0; y < ny; ++y) {
            const double rho = 1 + 0.001 * std::cos(2 * std::acos(-1.0) * x / nx);
            for (int i = 0; i < D::q; ++i)
                lattice.get(x, y)[i] = Bgk::equilibrium(i, rho, {0, 0}, 0);
        }

    for (int step = 0; step < 111; ++step)  // about half a period: 128 / 2 / 0.577
        collideAndStream(lattice, scratch);
    std::printf("density at x = 0: %.5f\n", dynamics->computeDensity(lattice.get(0, 0)));
}
```

Different dynamics can be assigned to different regions of the lattice. To add a collision model,
derive from `Dynamics<T, Descriptor>` in `core/dynamics.hpp`; `dynamics/trt.hpp` is a compact example.

## Errors

Constructors and file functions throw exceptions derived from `std::exception` when their arguments
or files are invalid. Stepping does not check for divergence.
