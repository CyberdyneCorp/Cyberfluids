# boundary-conditions (delta)

## ADDED Requirements

### Requirement: Free-slip plane
The library SHALL provide a free-slip plane by specular reflection, placed halfway between cells, for
axis-aligned faces and for edges and corners where such planes meet. It SHALL be usable as a symmetry
plane.

#### Scenario: Half channel
- **WHEN** a channel is cut at its centre plane and the cut is a free-slip plane
- **THEN** its velocity SHALL match the full channel within 1e-10

#### Scenario: Quarter duct
- **WHEN** a square duct is cut at both centre planes and both cuts are free-slip planes
- **THEN** its velocity SHALL match the full duct within 1e-10, including at the shared edge
