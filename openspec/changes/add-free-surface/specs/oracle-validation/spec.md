# oracle-validation (delta)

## ADDED Requirements

### Requirement: Free-surface oracle
The free surface SHALL be compared with a stored Palabos dam-break run with the same geometry,
gravity, viscosity and walls. The generator, its parameters and the Palabos revision SHALL be
recorded.

#### Scenario: Dam break against Palabos
- **WHEN** a column of 80 x 80 cells collapses in a no-slip channel for 5,600 steps
- **THEN** the front position and the liquid height half a column from the wall SHALL stay within 5%
  of the stored reference
