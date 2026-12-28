# Design

- **Relaxation zones instead of a paddle.** They make and absorb waves with the same code, and need
  no moving wall or controller (Jacobsen et al. 2012). The pull is `1 - exp(-rate s^2.5)` per step,
  with `s` from 0 at the inner edge to 1 at the side.
- **The outermost cells are set to the wave.** The side of the tank is a wall, which would stop the
  flow a wave needs there. Without this, the wave came out 5% low with 30% reflection; with it,
  0.3% and 0.6%.
- **The surface is relaxed per column.** The difference between the target and the actual height of a
  column is shared by its interface cells, and the next step converts those that become full or
  empty. Relaxing each cell's fill separately fails where a steep surface has two interface cells in
  one column.
- **Absorbing needs longer zones than issue #12 assumes.** A zone of a third of a wavelength pulling
  towards still water reflects 9-12% for rates between 1.5 and 4 per second. Half a wavelength
  reflects 2%, and two thirds 0.6%.
- **Waves have no units of their own.** They work in SI or in cells and steps, as long as the inputs
  agree, so the zones need no conversion.
- **The inflow callback replaces the constant.** `WindTunnel3D` without a callback computes exactly
  what it did before.
