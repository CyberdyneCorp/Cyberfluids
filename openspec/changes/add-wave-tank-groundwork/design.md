# Design

- **Lattice density is 1.** `Units::rho` is the physical density of lattice density 1, so force
  scales as `rho dx^4 / dt^2` and torque as `rho dx^5 / dt^2`.
- **The compressibility warning is a value.** `Units::compressibilityWarning(depth)` returns the
  message, or nothing. A header should not print; the solver decides where the message goes.
- **Free slip as a transformed pull.** A pull that leaves the domain through a free-slip plane is
  mirrored: the source cell is reflected back inside and the direction's normal component is
  flipped. Applying this per axis covers edges and corners without special cases, and is exactly
  the state a mirrored domain would hold.
- **Exact spacing without changing CyberMeshGenerator.** It derives the cell size from the bounding
  box of all points. The loader adds two unreferenced points that widen the longest axis to a whole
  number of cells, so the requested spacing comes out exactly.
- **`RevolvedProfile` distances are exact.** The distance is taken to the profile's segments in the
  (radius, height) half-plane. The closing line along the axis is inside the body and is ignored.
