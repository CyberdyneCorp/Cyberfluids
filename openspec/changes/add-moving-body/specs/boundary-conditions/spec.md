# boundary-conditions (delta)

## ADDED Requirements

### Requirement: Moving rigid body
The library SHALL couple a rigid body to the free-surface flow in both directions, from a
signed-distance field sampled at the position of the body. The total mass of water SHALL NOT change
as the body moves.

#### Scenario: Towed sphere
- **WHEN** a sphere is towed through still water, and the same sphere is held in an equal stream
- **THEN** the drag SHALL agree within 2%

#### Scenario: Settling sphere
- **WHEN** a sphere settles in the tank of ten Cate et al. (2002) at Re = 4.1, 11.6 and 31.9
- **THEN** its peak speed SHALL be within 5% of the measured one

#### Scenario: Floating body
- **WHEN** a body floats freely in still water
- **THEN** its mean draft SHALL be within 0.1 cells of Archimedes' law

#### Scenario: Water balance
- **WHEN** a body moves up and down through the surface
- **THEN** the total mass of water SHALL be conserved to rounding error
