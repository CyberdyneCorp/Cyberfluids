# Tasks

## 1. C ABI
- [x] 1.1 `cf_sim_*` declarations and implementation over every solver
- [x] 1.2 Backend selection (CPU / CUDA / OpenCL) and availability query
- [x] 1.3 Fix geometry linking on Linux; link GPU components into the C ABI library
- [x] 1.4 `tests/test_sim_capi.cpp`

## 2. Rust binding
- [x] 2.1 `bindings/rust` crate with safe wrappers and tests

## 3. Studio
- [x] 3.1 Scenario catalogue, worker thread, field rendering
- [x] 3.2 GPUI interface: scenarios, parameters, viewport, charts, export, checkpoints
- [x] 3.3 Validation suite, in the UI and as `--check`
- [x] 3.4 Unit tests and headless UI tests

## 4. Documentation
- [x] 4.1 Site configuration, landing page, theory, model guides, API reference, studio guide
- [x] 4.2 Correct stale statements in existing pages
- [x] 4.3 Doxygen reference for the C++ headers

## 5. CI and release
- [x] 5.1 Pages deployment workflow; geometry build and Rust jobs in CI
- [x] 5.2 `just studio`, `just docs` recipes; changelog and README
- [x] 5.3 `openspec validate --all --strict`
