# collision-dynamics (delta)

## ADDED Requirements

### Requirement: Smagorinsky large-eddy simulation
The library SHALL provide a D3Q19 MRT collision with uniform body force whose shear relaxation rate
includes a Smagorinsky eddy viscosity `Cs^2 |S|`, computed in each cell from its non-equilibrium
stress. The contribution of the body force to that stress SHALL be excluded.

#### Scenario: Uniform shear
- **WHEN** a flow has a uniform strain rate `|S|`
- **THEN** the eddy viscosity SHALL equal `Cs^2 |S|` within 1%

#### Scenario: Model switched off
- **WHEN** `Cs` is 0
- **THEN** the result SHALL equal the forced MRT collision bit for bit

#### Scenario: Low viscosity
- **WHEN** a 3D lid-driven cavity runs at `tau0 - 0.5 = 3e-4` for 100,000 steps
- **THEN** every value SHALL remain finite

#### Scenario: Force without shear
- **WHEN** a uniform force accelerates a uniform flow
- **THEN** the eddy viscosity SHALL be negligible compared with the molecular viscosity
