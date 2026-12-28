# interactive-studio (delta)

## ADDED Requirements

### Requirement: Interactive scenario exploration
The project SHALL provide a desktop application, built with Rust and GPUI, that lets a user select
any shipped scenario, adjust its physical parameters, and run, pause, single-step and reset it
while its fields are displayed live. The interface SHALL remain responsive while a simulation
advances.

#### Scenario: Run a scenario
- **WHEN** the user selects a scenario and presses run
- **THEN** the selected field SHALL update as the simulation advances and the step count,
  throughput and diagnostics SHALL be shown

#### Scenario: Change parameters
- **WHEN** the user changes a parameter
- **THEN** the simulation SHALL be rebuilt with the new value and restarted from step zero

#### Scenario: Diverged simulation
- **WHEN** a simulation produces non-finite values
- **THEN** the application SHALL stop it and tell the user that it diverged

### Requirement: Field inspection and export
The application SHALL let the user choose the displayed field and colour map, move the slice plane
of a 3D simulation, overlay the in-plane velocity, and read the value under the pointer. It SHALL
export VTK and PNG, and SHALL save and restore checkpoints where the solver supports them.

#### Scenario: Inspect a value
- **WHEN** the pointer is over the field view
- **THEN** the cell coordinates and the field value there SHALL be shown

### Requirement: Built-in validation suite
The application SHALL include checks comparing simulations against analytic solutions, conservation
laws or stored reference data, and SHALL report the measured value and the tolerance for each. The
same checks SHALL be runnable without a display from the command line.

#### Scenario: Headless validation
- **WHEN** the application is started with `--check`
- **THEN** it SHALL run the checks, print each result, and exit non-zero if any check fails

#### Scenario: Check not applicable to the build
- **WHEN** a check needs a component the loaded library lacks
- **THEN** it SHALL be reported as skipped with the reason, not as passed
