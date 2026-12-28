# Add an interactive GPUI studio and a GitHub Pages documentation site

## Why

Every physical model in Cyberfluids is implemented and tested, but most of it can only be
reached from C++: the C ABI exposes the 2D cavity and the wind tunnel, so no binding can drive
thermal, multiphase, porous or channel flow, pick a collision model, or select a GPU backend.
There is no way to *look at* a running simulation without exporting VTK, and the documentation
is a set of Markdown files with no published site, no theory pages and no API reference.

## What Changes

- **Uniform simulation C ABI (`cf_sim_*`)** — one opaque handle over every solver (2D/3D cavity,
  Poiseuille, Rayleigh-Bénard, single- and two-component Shan-Chen, porous box, wind tunnel on
  CPU/CUDA/OpenCL) with self-describing fields, diagnostics and profiles, plus VTK export and
  checkpoint/restart. The existing `cf_cavity2d_*` / `cf_wind_tunnel_*` functions are unchanged.
- **Rust binding (`bindings/rust`)** — a safe, dependency-free crate over that ABI.
- **Cyberfluids Studio (`gui/`)** — a GPUI desktop app to configure, run, inspect and validate
  every scenario, with a headless `--check` mode running the same validation suite.
- **Documentation site** — MkDocs Material over the existing `docs/`, extended with theory,
  per-model guides, API references and a studio guide, with Doxygen output for the C++ headers,
  deployed to GitHub Pages by CI.
- **Fix:** `-DCYBERFLUIDS_GEOMETRY=ON` did not link on Linux (the static geometry component was
  not position-independent but is absorbed into the shared C ABI library).

## Non-goals

- Replacing ParaView: the studio shows 2D slices, not volume rendering or 3D streamlines.
- Running the studio in the browser, or shipping prebuilt studio binaries.
- Extending the Python and Swift bindings to `cf_sim_*` (a follow-up).
