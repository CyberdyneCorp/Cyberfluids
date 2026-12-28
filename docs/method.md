# The method

A Lattice Boltzmann simulation does not solve the Navier-Stokes equations directly. It moves
groups of particles over a regular grid and lets them collide. Averaged over many cells and
steps, their motion follows the Navier-Stokes equations at low Mach number.

## Populations

Each cell stores a few numbers \(f_i\), called populations: how much fluid is moving with each
of a fixed set of velocities \(\mathbf{c}_i\). The set is named by dimension and size. D2Q9 has 9
velocities in 2D; D3Q19 has 19 in 3D. Density and velocity are sums over a cell's populations:

\[
\rho = \sum_i f_i, \qquad \rho\,\mathbf{u} = \sum_i f_i\,\mathbf{c}_i
\]

## One step

```mermaid
flowchart LR
    M["Read density<br/>and velocity"] --> C["Collide<br/>within each cell"]
    C --> S["Stream<br/>to neighbours"]
    S --> B["Apply<br/>boundaries"]
    B --> M
```

**Collide.** The populations of a cell relax towards the equilibrium for its density and velocity.
In the simplest model, BGK, they do so at a single rate \(\omega\):

\[
f_i^\ast = f_i - \omega\,\bigl(f_i - f_i^\mathrm{eq}(\rho, \mathbf{u})\bigr)
\]

\[
f_i^\mathrm{eq} = w_i\,\rho\left(1 + \frac{\mathbf{c}_i\cdot\mathbf{u}}{c_s^2}
 + \frac{(\mathbf{c}_i\cdot\mathbf{u})^2}{2c_s^4} - \frac{\mathbf{u}\cdot\mathbf{u}}{2c_s^2}\right),
\qquad c_s^2 = \tfrac{1}{3}
\]

**Stream.** Each population moves to the neighbouring cell its velocity points at.

The relaxation rate sets the viscosity, in units of cells and steps:

\[
\nu = c_s^2\left(\frac{1}{\omega} - \frac{1}{2}\right)
\]

It must lie between 0 and 2. Close to 2 the viscosity approaches zero and the simulation becomes
unstable. [Choosing parameters](parameters.md) explains how to pick it.

## Collision models

BGK is the fastest to compute and the default. The others damp the parts of the populations that do
not affect the flow, which helps when \(\omega\) is close to 2.

| Model | Class | Idea |
|---|---|---|
| BGK | `BGKdynamics` | One rate for everything |
| TRT | `TRTdynamics` | Separate rates for symmetric and antisymmetric parts |
| MRT | `MRTdynamics`, `MRTdynamics3D` | A rate for each moment |
| Regularized | `RegularizedBGKdynamics` | Rebuilds populations from density, velocity and stress |

**Turbulence.** At high Reynolds numbers the smallest eddies do not fit on the grid, and the simulation
becomes unstable. `SmagorinskyMRTdynamics3D` adds the viscosity those eddies would provide, in each
cell, in proportion to how fast the fluid is being sheared there:

```cpp
#include <cstdio>
#include <memory>
#include <cyberfluids/dynamics/smagorinsky.hpp>
#include <cyberfluids/solver/lid_driven_cavity.hpp>

namespace cf = cyberfluids;
using Les = cf::SmagorinskyMRTdynamics3D<double, cf::descriptors::D3Q19>;

int main() {
    const double omega = 1 / (0.5 + 3e-4);  // unstable without the turbulence model
    cf::solver::LidDrivenCavity3D<> cavity(16, 16, 16, omega, /*lidVelocity=*/0.1);
    auto& lattice = cavity.lattice();
    lattice.attributeDynamics(lattice.getBoundingBox(), std::make_shared<Les>(omega));
    cavity.run(2'000);
    std::printf("%g\n", cavity.velocity(8, 8, 14)[0]);
}
```

The third argument of its constructor is the Smagorinsky constant, 0.12 by default. Larger values are
more stable and more dissipative.

Further models add physics: `ForcedBGKdynamics` and `ExternalForceBGKdynamics` apply a body force
with Guo's scheme, `PorousForcedBGKdynamics` handles [partly solid cells](models/porous.md), and
`AdvectionDiffusionBGKdynamics` transports [temperature](models/thermal.md).

## Boundaries

| Boundary | How it works |
|---|---|
| No-slip wall | *Bounce-back*: populations that would leave return the way they came. The wall lies half a cell outside the last fluid cell. |
| Curved wall | *Interpolated bounce-back*: accounts for where along the link the wall lies. |
| Moving wall | Bounce-back that adds the wall's momentum. It conserves mass in a closed domain. |
| Fixed velocity | *Zou/He*: solves for the unknown populations at the boundary. |
| Free slip | *Specular reflection*: populations bounce off like light off a mirror. Also serves as a symmetry plane. |
| Periodic | Populations leaving on one side enter on the opposite one. |
| Obstacle | Cells inside the solid reverse all their populations. Imported meshes are converted to such cells. |

## Limits

The method is accurate for flow that is slow compared with the lattice speed of sound,
\(c_s \approx 0.577\) cells per step. Errors grow with the square of the Mach number
\(u/c_s\), so keep speeds below about 0.1.

## Further reading

T. Krüger et al., *The Lattice Boltzmann Method: Principles and Practice*, Springer, 2017.
