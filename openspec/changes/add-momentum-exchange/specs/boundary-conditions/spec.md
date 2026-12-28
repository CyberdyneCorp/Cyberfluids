# boundary-conditions (delta)

## ADDED Requirements

### Requirement: Force and torque on a body
The library SHALL compute the force on a body and its torque about a given point from the momentum
exchanged over every link between fluid and body, for walls at rest or moving. The pressure of the
reference density SHALL be excluded, so that the result is correct for a partly wetted body.

#### Scenario: Forced channel
- **WHEN** a force-driven channel is steady
- **THEN** the force on its walls SHALL equal the body force times the fluid volume within 1e-6

#### Scenario: Sphere drag
- **WHEN** a sphere is held in a stream at Re = 100 in a domain of 24 x 16 x 16 diameters
- **THEN** its drag coefficient SHALL be within 5% of 1.09

#### Scenario: Wind tunnel obstacle
- **WHEN** the flow around a wind-tunnel obstacle is steady
- **THEN** the reported force and torque SHALL equal the momentum and angular momentum lost by the
  surrounding flow

### Requirement: Interpolated bounce-back
The library SHALL provide bounce-back for a wall at any fraction of a link, reducing to halfway
bounce-back at one half.

#### Scenario: Wall position
- **WHEN** a channel's walls lie at a fraction q of the link
- **THEN** its velocity profile SHALL converge at second order to the parabola between those walls
