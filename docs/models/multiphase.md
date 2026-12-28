# Multiphase fluids

The Shan-Chen model adds a force between neighbouring cells. Fluid then separates into phases by
itself, with surface tension, and there is no interface to track.

## Liquid and vapour

Particles of a single fluid attract each other. If the attraction \(G\) is strong enough, below about
\(-4/\rho_0\), a uniform fluid splits into dense liquid and thin vapour.

![Liquid and vapour separating](../images/studio/phase-separation.webp)

```cpp
#include <cstdio>
#include <cyberfluids/solver/shan_chen_2d.hpp>

int main() {
    cyberfluids::ShanChenParameters<double> attraction{.G = -5, .rho0 = 1};
    cyberfluids::solver::ShanChen2D<> fluid(128, 128, /*omega=*/1, attraction);
    fluid.initDensity(/*mean=*/1, /*noise=*/0.01);
    fluid.run(2'000);
    const auto [vapour, liquid] = fluid.minMaxDensity();
    std::printf("vapour %.2f, liquid %.2f\n", vapour, liquid);
}
```

The force on a cell depends on the densities around it through \(\psi(\rho)\):

\[
\mathbf{F}(\mathbf{x}) = -G\,\psi(\mathbf{x})\sum_i w_i\,\psi(\mathbf{x}+\mathbf{c}_i)\,\mathbf{c}_i,
\qquad \psi(\rho) = \rho_0\left(1 - e^{-\rho/\rho_0}\right)
\]

which gives the equation of state \(p = c_s^2\rho + \tfrac12 c_s^2 G\,\psi^2\).

### Droplets

`initDroplet(rhoLiquid, rhoVapour, radius)` starts from a round droplet. Surface tension \(\sigma\)
raises the pressure inside by \(\sigma/R\) (Laplace's law).

![A droplet in equilibrium](../images/studio/droplet.webp)

Small currents circle a droplet even at rest. They are a known artefact of the model and grow with the
density ratio.

## Two immiscible fluids

Two fluids, each on its own lattice, repel each other, like oil and water. A mixture separates when
\(G\) times the mean density exceeds about 1.

![Two fluids separating](../images/studio/mixture.webp)

```cpp
#include <cstdio>
#include <cyberfluids/solver/multi_component_shan_chen_2d.hpp>

int main() {
    cyberfluids::solver::MultiComponentShanChen2D<> mixture(128, 128, /*omega=*/1, /*G=*/1.8);
    mixture.initMixed(/*mean=*/0.7, /*noise=*/0.035);
    mixture.run(2'000);
    std::printf("separation %.2f\n", mixture.segregation());  // 0 mixed, 1 fully separated
}
```

Repulsion that is too strong makes the simulation unstable. With a mean density of 0.7, stay at or
below \(G = 1.9\).

**Validation.** Tests check that separation happens above the critical coupling and not below it, that
mass is conserved, and that droplets of different sizes give the same surface tension.
