# language-bindings (delta)

## ADDED Requirements

### Requirement: Uniform simulation C ABI
The C ABI SHALL expose every shipped solver through a single opaque simulation handle, with one
constructor per scenario and a shared surface to advance it, enumerate and read its fields as 2D
slices, read scalar diagnostics and a one-dimensional profile, and write VTK. Where an analytic
solution exists, the profile SHALL provide it as a reference.

#### Scenario: Drive any solver without solver-specific readout code
- **WHEN** a client creates a simulation of any scenario and advances it
- **THEN** it SHALL be able to list the available fields and diagnostics by name and read them
  through the same functions for every scenario

#### Scenario: Invalid parameters are rejected
- **WHEN** a constructor receives a relaxation rate outside (0, 2) or a non-positive extent
- **THEN** it SHALL return NULL and `cf_last_error()` SHALL describe the problem

#### Scenario: Unavailable backend
- **WHEN** a wind tunnel is requested on a GPU backend that is not compiled in or has no device
- **THEN** creation SHALL fail with an error naming the backend, and SHALL NOT fall back silently

### Requirement: C ABI error reporting
Simulation calls SHALL report failure through their return value, with a message available from
`cf_last_error()`. No C++ exception SHALL cross the ABI.

#### Scenario: Failed export
- **WHEN** a VTK export targets a path that cannot be written
- **THEN** the call SHALL return an error and `cf_last_error()` SHALL describe it

### Requirement: Checkpoint through the C ABI
Simulations whose state is a single host lattice SHALL support saving and restoring a checkpoint
through the C ABI. Others SHALL report that checkpoints are unsupported.

#### Scenario: Resume from a checkpoint
- **WHEN** a checkpoint is restored into a simulation created with the same parameters and both
  are advanced equally
- **THEN** their fields SHALL be identical

### Requirement: Rust binding
The library SHALL provide a Rust crate wrapping the simulation C ABI in a safe interface: owned
handles released on drop, errors as `Result`, and fields copied into owned buffers.

#### Scenario: Drive a simulation from Rust
- **WHEN** a Rust program creates a simulation, advances it and reads a field slice
- **THEN** the simulation SHALL run through the C++ core with no `unsafe` code in the program
