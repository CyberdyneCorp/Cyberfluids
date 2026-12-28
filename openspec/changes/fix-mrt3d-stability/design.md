# Design

- **Cause.** Relaxing moments at different rates can only be shown to damp every disturbance of a fluid
  at rest if the moments are orthogonal under the lattice weights. The basis of d'Humieres (2002) is
  not. A linear stability analysis over all wave directions gives a growth of 0.0072 per step at
  `nu = 1e-4` for the old basis, and none for the new one from `nu = 1e-6` to `1e-2`.
- **With a mean flow** both bases have limits: at `nu = 1e-4` and speed 0.1 the growth is 0.0025 per
  step for the new basis, 0.0070 for the old one and 0.0023 for BGK. The turbulence model remains
  necessary there.
- **D2Q9** showed no growth at rest with its default rates, so it is unchanged.
