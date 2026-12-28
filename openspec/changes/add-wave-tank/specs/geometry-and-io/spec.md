# geometry-and-io (delta)

## MODIFIED Requirements

### Requirement: Checkpoint and restart
The library SHALL serialize the live state of a simulation to a NumPy file and restore it
byte-exactly, so an interrupted simulation resumes bit-for-bit from the last checkpoint. For solvers
whose only state is the lattice populations (the `{q, ncells}` distribution functions), this is a
`.npy` file. For the wave tank it is a `.npz` file that also holds cell flags, mass, fill level, the
time and the state of the body. Loading SHALL reject a file whose shape does not match the target.

#### Scenario: Resume from checkpoint
- **WHEN** a simulation is checkpointed at step N and later restarted from that checkpoint
- **THEN** continuing to step M SHALL yield bit-identical state to an uninterrupted run to step M
  (on a deterministic backend)

#### Scenario: Round-trip fidelity
- **WHEN** populations are saved and then loaded into a matching lattice
- **THEN** the restored populations SHALL be byte-identical to the saved ones

#### Scenario: Shape mismatch rejected
- **WHEN** a checkpoint is loaded into a lattice of different `q` or `ncells`
- **THEN** the load SHALL fail rather than corrupt state

#### Scenario: Wave tank checkpoint
- **WHEN** a wave tank with a moving body is checkpointed, and a tank set up the same way loads the file
- **THEN** both SHALL continue with bit-identical surface heights, body motion and forces

## ADDED Requirements

### Requirement: Partial VTK export
The wave tank SHALL write VTK files that cover a chosen box and take every n-th cell, with point
positions in metres.

#### Scenario: Sub-box with stride
- **WHEN** a box and a stride of 2 are given
- **THEN** the file SHALL hold only cells inside the box, with twice the cell size as spacing
