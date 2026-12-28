# collision-dynamics (delta)

## ADDED Requirements

### Requirement: Stability of D3Q19 MRT at rest
The D3Q19 MRT moment basis SHALL be orthogonal under the lattice weights, so that disturbances of a
fluid at rest do not grow at any positive viscosity.

#### Scenario: Noise at rest
- **WHEN** a periodic box with weak random motion runs with `nu = 1e-4` and the default rates
- **THEN** the kinetic energy SHALL decrease

#### Scenario: Still water at low viscosity
- **WHEN** the surface of still water is disturbed by 1e-6 cells with `nu = 1e-4`
- **THEN** after 3000 steps the disturbance SHALL still be of that size or smaller
