# core-data-structures (delta)

## ADDED Requirements

### Requirement: Physical unit conversion
The library SHALL provide a `Units` type, defined by a cell size, a time step and a reference
density, that converts length, time, velocity, acceleration, viscosity, pressure, force and torque
between SI and lattice units in both directions. It SHALL report the Mach number and relaxation time
of a flow, and SHALL warn when the hydrostatic density rise `g h / cs^2` exceeds 0.02. It SHALL
reject a cell size, time step or density that is not positive and finite.

#### Scenario: Round trip
- **WHEN** a quantity is converted to lattice units and back
- **THEN** the result SHALL equal the original within 1e-12 relative

#### Scenario: Deep water with a long time step
- **WHEN** `g h / cs^2` exceeds 0.02 for the given depth
- **THEN** a warning naming the value SHALL be returned

### Requirement: Cell classification
The library SHALL provide a per-cell flag field, one byte per cell in the lattice's cell order, that
classifies each cell as gas, interface, fluid, solid or body.

#### Scenario: Shared indexing
- **WHEN** a flag is written at (x, y, z)
- **THEN** it SHALL be readable at the lattice cell index of (x, y, z)
