# physical-models (delta)

## ADDED Requirements

### Requirement: Rigid body motion
The library SHALL advance a rigid body under a force and torque, with a choice of free motions along
and about each axis. Motions that are not free SHALL keep the velocity they were given.

#### Scenario: No torque
- **WHEN** a body with three different moments of inertia tumbles freely
- **THEN** its angular momentum SHALL be conserved
