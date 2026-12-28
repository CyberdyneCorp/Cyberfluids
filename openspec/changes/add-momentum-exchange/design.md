# Design

- **Compare populations before and after streaming.** What left the fluid along a link and what came
  back is all that is needed, so one function serves halfway, interpolated and solid-fraction walls.
- **Subtract the rest weights.** The pressure of lattice density 1 cancels around a closed, wetted
  body but not around a floating one, where it would exceed the real load by orders of magnitude.
- **Callables describe the body.** The caller says which cells are fluid and body, and where the wall
  is. Later steps can answer from flags and a signed-distance field without changing this code.
- **The wind tunnel counts every cell with a solid fraction above 0.** Partly solid cells take
  momentum too. The result is the momentum entering that region: exact in steady flow, and off by the
  region's own rate of change otherwise.
- **Drag needs resolution.** At Re = 100 the drag error is 26%, 9% and under 5% at 6, 9 and 12 cells per
  diameter. CI checks the first two in a small domain; `test_sphere_drag full` is the full check.
