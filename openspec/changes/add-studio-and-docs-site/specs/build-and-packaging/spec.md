# build-and-packaging (delta)

## ADDED Requirements

### Requirement: Optional components link into the C ABI library
Optional components (geometry import and the CUDA and OpenCL wind tunnels) SHALL link into the
shared C ABI library on every platform where they build, so bindings can use them.

#### Scenario: Geometry build on Linux
- **WHEN** the project is configured on Linux with `-DCYBERFLUIDS_GEOMETRY=ON` and built
- **THEN** the shared C ABI library SHALL link and STL import SHALL work through the C ABI

### Requirement: Rust and documentation checks in CI
CI SHALL build the Rust binding and the studio, run their tests, and build the documentation site
in strict mode on every pull request.

#### Scenario: Rust regression
- **WHEN** a pull request breaks the Rust binding or the studio
- **THEN** CI SHALL fail
