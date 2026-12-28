# Design

- **Single phase.** Air is 800 times lighter than water, so it only sets a constant pressure at the
  surface (Koerner et al. 2005). Liquid mass moves by counting the populations that cross each link.
- **The pressure is imposed at the surface, not at the link midpoint.** The usual rule puts the gas
  pressure halfway along the link to the gas, up to one cell away from the real surface. Here the
  imposed density is moved to where the filled fraction puts the surface. On still water this cut the
  pressure error from 4-12% to below 0.1%, in water 16 to 20 cells deep.
- **The pressure gradient is read from the liquid.** Assuming a hydrostatic gradient makes waves slow
  (period +2.7% at 64 cells per wavelength), because the water under a wave accelerates. Fitting it
  to cells two links below the surface brings the error to +0.2%. Cells one link below are too close:
  a nearly empty interface cell then amplifies pressure noise and the run diverges.
- **Conversion passes do not depend on cell order.** Each pass writes only its own cell and reads
  only finished passes, so results are the same for any number of threads and map directly to a GPU.
- **Filling wins over emptying.** A cell about to empty next to a newly filled one stays interface,
  so liquid never touches gas.
- **No mass is dropped.** Excess mass goes to neighbouring interface cells. If there are none, it is
  spread over the whole surface.
- **Hydrostatic start is linear in depth**: `rho = 1 + 3 g depth`. The force is uniform per volume,
  so this is the exact rest state; the exponential in issue #12 differs only at second order.
- **Palabos comparison at 80 cells per column.** At 20 cells the fronts differ by 10%, at 40 by 6% and
  at 80 by 2.6%. The front on a no-slip floor converges slowly, so a coarse comparison would test the
  grid rather than the method. The height at the wall is left out for the same reason.
