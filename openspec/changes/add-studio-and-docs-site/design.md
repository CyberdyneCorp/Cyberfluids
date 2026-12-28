# Design

## One handle, self-describing

A per-solver C function family would need about ten near-identical sets of functions, repeated
in every binding. `cf_sim` instead has one constructor per scenario and a single shared surface
for everything else. Fields, diagnostics and the profile are enumerated by index and name, so a
client renders whatever a solver offers without knowing which solver it is.

Fields are read as **2D slices** (`axis`, `index`), not volumes: that is what a viewer needs, and
it keeps readout cost proportional to what is displayed. 2D solvers have `nz = 1`.

## Errors

No C++ exception crosses the ABI. Fallible calls return `NULL` or `-1` and set a thread-local
message readable with `cf_last_error()`. Relaxation rates are validated to the open interval
(0, 2), outside which LBM is unconditionally unstable.

## Checkpoints

Available for solvers whose state is a single lattice. Rayleigh-Bénard and two-component
Shan-Chen hold two lattices, which the one-file `.npy` format cannot represent, and GPU tunnels
keep populations on the device; these report the capability as absent.

## Studio threading

The simulation lives on one worker thread, which owns the handle. The UI sends commands over a
channel and reads the most recent frame from a one-slot mailbox, so a slow solver never blocks
the UI and a fast one never queues stale frames.

## Validation suite

Checks live in a module with no UI dependency, and each compares a run against an analytic
solution, a conservation law or the stored Palabos reference. The studio and `--check` share it.

## Documentation

MkDocs Material reads the existing `docs/` in place, so pages stay readable on GitHub. A small
build hook rewrites links that leave `docs/` (specs, sources) to GitHub URLs, and
`mkdocs build --strict` fails CI on a broken link.
