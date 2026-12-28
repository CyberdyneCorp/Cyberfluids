# Porous media

Flow through a medium too fine to resolve, such as sand or foam. Each cell has a solid fraction
\(n_s\) between 0 (open) and 1 (solid), and that share of the fluid is turned back at every step.

![Flow through a uniform porous medium](../images/studio/porous.webp)

```cpp
#include <cstdio>
#include <cyberfluids/solver/porous_flow_2d.hpp>

int main() {
    const double solid = 0.1;
    cyberfluids::solver::PorousBox2D<> box(64, 64, /*omega=*/1, /*forceX=*/1e-5);
    box.setUniformSolidFraction(solid);
    box.run(2'000);
    std::printf("flux %.6e, Darcy %.6e\n", box.meanFluxVelocityX(),
                box.analyticFluxVelocityX(solid));
}
```

A uniform medium follows Darcy's law, in which flux is proportional to force:

\[
U = \frac{(1 - n_s)}{2\,n_s\,\rho}\,F_x, \qquad k = \nu\,\frac{1 - n_s}{2\,n_s}
\]

where \(k\) is the permeability. For a medium that varies in space, pass a function:

```cpp
#include <cyberfluids/solver/porous_flow_2d.hpp>

int main() {
    cyberfluids::solver::PorousBox2D<> box(64, 64, 1, 1e-5);
    // A denser layer across the middle.
    box.setSolidFraction([](auto, auto y) { return y > 24 && y < 40 ? 0.5 : 0.01; });
    box.run(2'000);
}
```

The same mechanism, with a solid fraction of 1, forms the obstacles in the
[wind tunnel](wind-tunnel.md).

**Validation.** The flux matches Darcy's law to better than one part in a million.
