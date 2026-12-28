# build-and-packaging (delta)

## ADDED Requirements

### Requirement: Self-contained Rust crate
The Rust crate assembled by `scripts/package_crate.sh` SHALL contain all C++ sources it needs and compile them with only a C++20
compiler, without CMake and without network access during the build.

#### Scenario: Use from another project
- **WHEN** a Rust project depends on the assembled crate and is built
- **THEN** its program SHALL run simulations without a separately installed Cyberfluids or NumPP

#### Scenario: Own library
- **WHEN** `CYBERFLUIDS_LIB_DIR` names a folder with `libcyberfluids_c`
- **THEN** the crate SHALL link to that library instead of compiling the bundled sources

#### Scenario: Without TBB
- **WHEN** the TBB headers are missing on Linux
- **THEN** the build SHALL succeed with a warning, and simulations SHALL run on one core
