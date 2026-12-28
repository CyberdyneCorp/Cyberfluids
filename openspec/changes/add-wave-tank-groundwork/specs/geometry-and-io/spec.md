# geometry-and-io (delta)

## ADDED Requirements

### Requirement: Voxelization at a given cell size
The mesh loader SHALL accept a cell size and produce a grid with exactly that spacing covering the
mesh, and SHALL reject a cell size that is not positive and finite.

#### Scenario: Requested spacing
- **WHEN** a mesh is voxelized with a cell size that does not divide its length
- **THEN** the grid SHALL have the requested spacing, cover the whole mesh and reproduce its volume

### Requirement: Cylinder and revolved-profile primitives
The analytic voxelizer SHALL provide a capped cylinder along any axis and a body of revolution about a
vertical axis given by a profile of radius and height, both with exact signed distances.

#### Scenario: Conical hull
- **WHEN** a hull with a conical bottom and cylindrical side is voxelized as a revolved profile
- **THEN** its volume below the waterline SHALL match the exact value within the cell resolution
