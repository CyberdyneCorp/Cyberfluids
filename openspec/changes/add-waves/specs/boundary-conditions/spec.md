# boundary-conditions (delta)

## ADDED Requirements

### Requirement: Wave relaxation zones
The library SHALL provide bands along the sides of a free-surface tank that pull the water towards a
given wave every step, so that they make that wave and absorb others.

#### Scenario: Wave driven at both ends
- **WHEN** a wave 1.4 m high with a 7 s period runs for 3 periods in 13.6 m of water
- **THEN** its height and its wavelength at mid-tank SHALL be within 1% of theory

#### Scenario: Wave absorbed
- **WHEN** the far zone is half a wavelength long and pulls towards still water
- **THEN** less than 5% of the wave SHALL be reflected

### Requirement: Variable wind tunnel inflow
The wind tunnel SHALL accept an inflow velocity that varies in space and time.

#### Scenario: Sheared wind
- **WHEN** the inflow grows linearly with height in an empty tunnel
- **THEN** the velocity in the middle of the tunnel SHALL match it within 1%
