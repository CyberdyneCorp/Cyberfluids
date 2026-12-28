# Design

- **Reuse the MRT collision.** The model only chooses a relaxation rate, so it passes a callable to
  `collideWith` instead of copying the 19 x 19 transform.
- **Local strain rate.** The stress comes from `f - feq` in the cell itself. No neighbours are read,
  which keeps collision local on every backend.
- **Forcing is removed from the stress.** Guo forcing shifts `f - feq` by half a source. Adding
  `source / 2` before taking the norm cancels it, so gravity on water at rest adds no viscosity.
- **`Cs = 0` is exact.** `1 / tau` is written as `omega0 * 2 / (1 + sqrt(1 + k omega0^2))`, which
  returns `omega0` without rounding when `k = 0`.
