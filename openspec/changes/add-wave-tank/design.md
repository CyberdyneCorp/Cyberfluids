# Design

- **SI units at the surface, lattice units inside.** Only `WaveTank3D` converts.
- **Symmetry is hidden from the user.** With `symmetryY`, the solver halves the mass, inertia and
  outside force, and doubles the water's force, so inputs and results are those of the whole body.
  Motions that would break the symmetry are refused.
- **The tank fills on first use.** Waves, zones and the body can be given in any order before that,
  and are refused afterwards.
- **A checkpoint is one `.npz`** with populations, flags, mass, fill, and a vector with the step,
  the water in transit and the body. Everything is checked before anything is overwritten.
- **Bodies in the C interface** are a revolved profile or a mesh. Both are sampled every half cell.
- **Callbacks.** An exception in a Python force function is kept and raised by `run`, because it must
  not pass through C.
