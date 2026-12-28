# Changelog

All notable changes to Cyberfluids are documented here. The format is based on
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project aims to follow
[Semantic Versioning](https://semver.org/spec/v2.0.0.html) (pre-1.0: minor/patch may still
carry breaking changes while the API stabilizes).

## [Unreleased]

## [0.2.0] - 2026-12-28

Adds water with a free surface, ocean waves and floating bodies, a desktop studio, a Rust binding and a
documentation site.

### Added
- **Wave tank groundwork** (#12) — `Units` for SI conversion, `FlagField` for cell types, free-slip
  planes (`boundary/free_slip.hpp`), `Cylinder` and `RevolvedProfile` primitives, and mesh
  voxelization at a given cell size.
- **Force and torque on a body** (#12) — `boundary/momentum_exchange.hpp`, with interpolated
  bounce-back for curved walls, and `WindTunnel3D::obstacleForce()` for drag, lift and torque.
- **Large-eddy simulation** (#12) — `SmagorinskyMRTdynamics3D` keeps D3Q19 flows stable at very low
  viscosity.
- **Free surface** (#12) — `FreeSurfaceFlow` simulates water with a surface (volume of fluid), checked
  against still water, wave theory, the Martin & Moyce dam break and Palabos.
- **Waves** (#12) — `StokesWave` and `IrregularSea` (`physics/waves.hpp`), and `RelaxationZones` that
  make waves at the ends of a tank and absorb them. `WindTunnel3D::setInflow()` takes a velocity that
  varies in space and time.
- **Floating bodies** (#12) — `MovingBody` couples a rigid body to the free surface in both
  directions, with a choice of free motions and outside forces.
- **Wave tank** (#12) — `WaveTank3D` puts the free surface, waves and a floating body together in SI
  units, with checkpoints, partial VTK output, a C interface (`cf_wave_tank_*`) and `WaveTank` in
  Python and Swift.
- **Faster CPU solvers** (#12) — fields no longer re-check their type on every access, and the D3Q19
  MRT collision needs two matrix products instead of four. A wave tank runs 2 to 3 times faster.
- **Self-contained Rust crate** — `scripts/package_crate.sh` assembles a crate that contains the C++
  sources and compiles them itself, without CMake. It is not published on crates.io.
- **Studio** — a desktop application (`gui/`, Rust + GPUI) that runs every solver interactively,
  with field views, charts, VTK/PNG export and checkpoints. Its validation suite also runs without a
  window: `cyberfluids-studio --check`.
- **Documentation site** — guides, API pages and a generated C++ class reference, published to GitHub
  Pages from `docs/`.
- **Uniform C interface** — `cf_sim_*` drives every solver through one self-describing handle, with
  error messages (`cf_last_error`) and a choice of GPU backend.
- **Rust binding** — `bindings/rust`, a safe wrapper over `cf_sim_*`.
- `just studio`, `just check-physics`, `just docs` and `just docs-serve`.

### Fixed
- **D3Q19 MRT collision** (#12) — noise no longer grows in a fluid at rest when the viscosity is below
  about 1e-3 (lattice units). Results of D3Q19 MRT runs change slightly.
- The test macro `CF_CHECK_CLOSE` passed when the value was NaN.
- Building `cyberfluids_c` with `-DCYBERFLUIDS_GEOMETRY=ON` failed to link on Linux because the static
  geometry libraries were not position-independent.
- `backend/cpu.hpp` silently fell back to the serial loop when it was included before any standard
  header that defines `__cpp_lib_parallel_algorithm`.
- CI installed the latest OpenSpec, whose newer lints reject the existing specs. It is now pinned.

## [0.1.0] - 2026-07-06

Production-readiness release: Cyberfluids is now consumable by others — installable, packaged,
and governed — on top of the validated engine from 0.0.1.

### Added
- **Self-contained Python wheel** — `pip install ./bindings/python` builds the C ABI via
  scikit-build-core + CMake (NumPP fetched and statically linked into a single bundled
  `libcyberfluids_c`), so the wheel imports with no manual C++ build. `__init__.py` loads the
  bundled library from the installed package.
- **Installable package** — `install`/`export` rules and a generated `CyberfluidsConfig.cmake`
  so downstream projects can `find_package(Cyberfluids)` and link `Cyberfluids::core` /
  `Cyberfluids::c`. The C ABI shared library carries a semver `SOVERSION`.
- **Zero-setup dependency resolution** — NumPP is fetched at a pinned tag via FetchContent when
  it is not already installed, so a plain `cmake -B build` works with no manual checkout
  (`-DCYBERFLUIDS_FETCH_DEPS=OFF` to disable).
- **Benchmark reference** — `docs/benchmarks.md` records methodology and measured GLUPS across
  CPU / CUDA / OpenCL; the `bench/wind_tunnel_bench.cpp` harness runs via `just bench`.
- **Project governance** — `CONTRIBUTING.md`, `CODE_OF_CONDUCT.md`, `SECURITY.md`, this
  changelog, and GitHub issue/PR templates.

- **Consumability spec** — a portable OpenSpec "usable by others" readiness rubric
  (`openspec/specs/consumability`) consolidating the install/packaging/CI/versioning/governance
  requirements, reusable as an adoption checklist for other projects.

### Changed
- Documentation and OpenSpec specs brought back in sync with the shipped code (GPU backends
  marked validated, dependency mechanism corrected, spec `Purpose` placeholders filled).

## [0.0.1] - 2026-07-05

Initial tagged release — a zero-legacy C++20 Lattice Boltzmann CFD engine on the CyberdyneCorp
scientific suite (NumPP), single-node, no MPI.

### Added
- **Physics** — BGK / TRT / MRT / regularized / forced dynamics; D2Q9, D2Q5, D3Q7, D3Q19, D3Q27
  stencils (2D and 3D); single- and multi-component Shan-Chen multiphase; Boussinesq thermal
  (Rayleigh-Bénard); porous media (partial bounce-back); per-cell external forcing and
  advection-diffusion coupling.
- **Geometry & wind tunnel** — STL/OBJ import + voxelization (CyberMeshGenerator); a 3D D3Q19
  wind tunnel with off-lattice bounce-back (analytic sphere or imported mesh).
- **Backends** — CPU (`std::execution::par_unseq` + serial fallback); validated CUDA and OpenCL
  D3Q19 wind-tunnel device kernels (~30× the parallel CPU on an RTX 5060); Metal D2Q9 cavity.
- **Validation** — Palabos numerical oracle for the 2D and 3D lid-driven cavity; fp32 GPU
  agreement with the fp64 CPU oracle to ~1e-5.
- **Bindings & I/O** — Python (NumPy / DLPack) and Swift bindings over a stable C ABI;
  legacy-VTK structured-points output; checkpoint/restart.
- **Tooling** — a `justfile` (build, test, GPU, benchmark, spec), a GitHub Actions CI pipeline
  (Linux GCC + macOS Metal/Swift + OpenSpec validation), and in-repo OpenSpec specs.

[Unreleased]: https://github.com/CyberdyneCorp/Cyberfluids/compare/v0.2.0...HEAD
[0.2.0]: https://github.com/CyberdyneCorp/Cyberfluids/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/CyberdyneCorp/Cyberfluids/compare/v0.0.1...v0.1.0
[0.0.1]: https://github.com/CyberdyneCorp/Cyberfluids/releases/tag/v0.0.1
