# Cavity and channel flow

## Lid-driven cavity

A closed box whose top wall slides sideways and drags the fluid into a vortex. Its simple setup and
well-known solution make it the standard first test of a flow solver.

![2D lid-driven cavity](../images/studio/cavity-2d.webp)

```cpp
#include <cstdio>
#include <cyberfluids/solver/lid_driven_cavity.hpp>

int main() {
    const int n = 128;
    const double lid = 0.1, reynolds = 400;
    const double omega = 1 / (3 * lid * n / reynolds + 0.5);

    cyberfluids::solver::LidDrivenCavity2D<> cavity(n, n, omega, lid);
    cavity.run(10'000);
    cavity.writeCenterlines("cavity.csv");  // velocity along both centre lines
    std::printf("mass %.6f\n", cavity.totalMass());
}
```

`LidDrivenCavity2D` accepts any collision model as its third template argument:

```cpp
#include <cyberfluids/dynamics/trt.hpp>
#include <cyberfluids/solver/lid_driven_cavity.hpp>

namespace cf = cyberfluids;
using TrtCavity = cf::solver::LidDrivenCavity2D<
    cf::backend::Default, double, cf::TRTdynamics<double, cf::descriptors::D2Q9>>;

int main() {
    TrtCavity cavity(128, 128, 1.9, 0.1);
    cavity.run(1'000);
}
```

`LidDrivenCavity3D` is the same flow in a cube, on D3Q19 with BGK. The lid is the top *z* face and
moves along *x*.

![A slice through the 3D cavity](../images/studio/cavity-3d.webp)

**Validation.** The velocity along the centre lines matches [Palabos](../oracle-validation.md) to
within 1% of the lid speed (RMS) in 2D, and 2% on the coarser 3D grid.

## Channel flow

Fluid between two parallel plates, pushed along by a uniform force. It settles into a parabola:

\[
u_x(Y) = \frac{F_x}{2\rho\nu}\,Y\,(H - Y)
\]

where \(H\) is the number of cells across the channel, and cell \(y\) lies at \(Y = y + \tfrac12\).

![Channel flow with its analytic profile](../images/studio/channel.webp)

```cpp
#include <cstdio>
#include <cyberfluids/solver/poiseuille_channel.hpp>

int main() {
    const double omega = 1.0, force = 1e-5;
    cyberfluids::solver::PoiseuilleChannel2D<> channel(4, 31, omega, force);
    channel.run(15'000);
    std::printf("simulated %.6f, analytic %.6f\n", channel.velocity(0, 15)[0],
                channel.analyticUx(15, omega));
}
```

`PoiseuilleChannel3D` takes the collision model as its first template argument, for example
`ForcedMRTdynamics3D<double, descriptors::D3Q19>`.

**Validation.** The profile matches the parabola to within 0.1% of the peak speed.
