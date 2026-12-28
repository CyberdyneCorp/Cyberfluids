# Design

- **The hull is a signed-distance field in body axes,** sampled at the current position. It is never
  voxelized again. Only its bounding box is updated each step.
- **A second pass corrects the wall links.** The flow treats body cells as plain walls. The body then
  replaces the populations on its links using interpolated bounce-back and the local wall velocity,
  and sums the force. The flow itself needs no knowledge of bodies.
- **The wall is found by halving the link,** not from the distances at its two ends. Near an edge the
  two ends are closest to different faces. Together with sampling the shape every half cell, this
  brought the buoyancy of a small cylinder from 1.5% too low to 0.6%.
- **The force is corrected for the exact wall position.** Bounce-back passes on the pressure halfway
  along the link. With gravity, buoyancy then changed in steps of one layer of cells, and a flat
  hull floated 0.3 cells too high. The correction acts along the surface normal only.
- **Water is accounted for.** Moving walls add or remove water, and covered or uncovered cells do the
  opposite one whole cell at a time. The two cancel on average. The difference is kept in
  `FreeSurface::displaced` and passed to the surface at 1% per step, so the total never changes and
  the surface is not shaken when a flat face covers a whole layer.
- **Explicit coupling with the mean force of two steps.** This is stable while
  `couplingRatio = A / (sqrt(3) M)` is well below 1, in lattice units.
- **Remaining error.** Sideways, the hull still covers whole cells, so buoyancy carries the error of
  counting cells in its cross-section: 0.6% at 12 cells across, less for larger hulls.
