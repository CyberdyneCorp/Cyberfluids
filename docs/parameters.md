# Choosing parameters

All quantities are in **lattice units**: lengths in cells, times in steps, and densities close
to 1. A flow is described by its dimensionless numbers, so the task is to pick a grid and a speed
that give the right Reynolds number.

## Recipe

1. Pick the size \(L\) of the characteristic length in cells: the cavity width, the channel height or
   the obstacle's diameter. More cells are more accurate and more stable, but slower.
2. Pick a speed \(U\) between 0.02 and 0.1.
3. The viscosity follows from the Reynolds number, and the relaxation rate from the viscosity:

    \[
    \nu = \frac{U L}{\mathrm{Re}}, \qquad \omega = \frac{1}{3\nu + \tfrac{1}{2}}
    \]

4. Check \(\omega\). Below about 1.95 is usually safe. Above that, use more cells first, then a
   higher speed (up to 0.1), or a collision model other than BGK.

For example, a cavity with 128 cells, a lid speed of 0.1 and Re = 400 needs
\(\nu = 0.032\) and \(\omega = 1.678\).

=== "Python"

    ```python
    import cyberfluids as cf

    omega = cf.WindTunnel.omega_for_reynolds(u_in=0.1, l_char=128, re=400)
    print(round(omega, 3))  # 1.678
    ```

=== "C++"

    ```cpp
    #include <cstdio>
    #include <cyberfluids/solver/wind_tunnel3d.hpp>

    int main() {
        const double omega =
            cyberfluids::solver::WindTunnel3D<>::omegaForReynolds(/*uIn=*/0.1, /*lChar=*/128, /*re=*/400);
        std::printf("%.3f\n", omega);  // 1.678
    }
    ```

=== "Rust"

    ```rust
    fn main() {
        let omega = cyberfluids::omega_for_viscosity(0.1 * 128.0 / 400.0);
        println!("{omega:.3}"); // 1.678
    }
    ```

## How long to run

Two times matter, both in steps. Information crosses the domain in about \(L/U\), and viscosity
smooths it out in about \(L^2/\nu\). A steady state needs several times the longer one. Plot a
diagnostic such as the kinetic energy: when it stops changing, the flow is steady.

## Converting to physical units

Choose the real length \(L_p\) and speed \(U_p\) that correspond to \(L\) cells and the lattice speed
\(U\). Then

\[
\Delta x = \frac{L_p}{L}, \qquad \Delta t = \Delta x\,\frac{U}{U_p}
\]

Multiply lattice speeds by \(\Delta x/\Delta t\), times by \(\Delta t\), and viscosities by
\(\Delta x^2/\Delta t\).

In C++, `Units` does this for you:

```cpp
#include <cstdio>
#include <cyberfluids/core/units.hpp>

int main() {
    const cyberfluids::Units units{.dx = 0.2, .dt = 1e-3, .rho = 1025};  // m, s, kg/m^3
    const double gravity = units.toAcceleration(9.81);  // lattice units, for a solver
    std::printf("gravity %.3g, Mach %.3f\n", gravity, units.mach(1.5));
    if (const auto warning = units.compressibilityWarning(/*depth=*/13.6))
        std::printf("%s\n", warning->c_str());
}
```

`to...` functions convert from SI to lattice units and `from...` functions convert back. Under gravity,
the time step also has to be short enough for deep water not to be compressed;
`compressibilityWarning` checks that.

## When it goes wrong

| Symptom | Likely cause |
|---|---|
| Values become NaN | \(\omega\) too close to 2 or speed too high. Use more cells or a lower Reynolds number. |
| Checkerboard pattern | The start of an instability. The same remedies apply. |
| Density varies by more than a few percent in single-phase flow | Speed too high for the low-Mach assumption. |
| Result depends on the grid | Not resolved. Double \(L\) and compare. |
