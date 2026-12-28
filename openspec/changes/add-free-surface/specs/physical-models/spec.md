# physical-models (delta)

## ADDED Requirements

### Requirement: Free surface
The library SHALL simulate a liquid with a free surface in 3D by a single-phase volume-of-fluid
method. The gas SHALL act on the liquid only through a constant pressure, imposed at the position of
the surface inside each interface cell. Liquid and gas cells SHALL always be separated by interface
cells.

#### Scenario: Still water
- **WHEN** water at rest under gravity runs for 10,000 steps, with its surface anywhere in a cell
- **THEN** the surface SHALL move less than 0.05 cells
- **AND** the pressure SHALL equal `rho g d` within 0.5%
- **AND** the total mass SHALL change by less than 1e-6

#### Scenario: Standing wave
- **WHEN** a standing wave of small height is released with 64 cells per wavelength
- **THEN** its period SHALL match `omega^2 = g k tanh(k h)` within 1%

#### Scenario: Dam break experiment
- **WHEN** a square column of water collapses on a smooth floor
- **THEN** the front position SHALL match Martin & Moyce (1952) within 10%

#### Scenario: Violent flow
- **WHEN** a collapsing column hits the walls of a closed box
- **THEN** the total mass SHALL be conserved to rounding error
- **AND** no liquid cell SHALL touch a gas cell
