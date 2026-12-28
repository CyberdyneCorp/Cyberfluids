# physical-models (delta)

## ADDED Requirements

### Requirement: Water waves
The library SHALL provide regular waves by Stokes theory of first and second order and irregular
waves as a sum of linear ones. Each SHALL give the surface elevation, velocity and pressure at a
point and time, with an optional gradual start.

#### Scenario: Surface conditions
- **WHEN** the height of a second-order wave is halved
- **THEN** its error in the pressure and motion conditions at the surface SHALL fall by a factor of 8

#### Scenario: Dispersion
- **WHEN** a wave is created from its period and depth
- **THEN** its wavenumber SHALL satisfy `omega^2 = g k tanh(k h)` to rounding error
