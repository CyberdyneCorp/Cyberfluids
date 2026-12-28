# physical-models (delta)

## ADDED Requirements

### Requirement: Wave tank
The library SHALL provide a 3D wave tank in SI units with a free surface, incoming waves, zones that
absorb waves, and one rigid body coupled to the water, with an optional symmetry plane.

#### Scenario: Symmetry plane
- **WHEN** the same case runs as a whole tank and as half a tank with a symmetry plane
- **THEN** the motion of the body and the force on it SHALL agree within 1e-6

#### Scenario: Water balance in waves
- **WHEN** a floating body moves in waves for 9 periods in a closed tank
- **THEN** the mass of water SHALL change by less than 0.1%
