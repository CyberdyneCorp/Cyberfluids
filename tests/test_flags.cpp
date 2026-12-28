/// FlagField: byte storage in the lattice's own cell order.

#include <cstdio>

#include "cyberfluids/core/descriptors.hpp"
#include "cyberfluids/core/flags.hpp"
#include "cyberfluids/core/lattice.hpp"
#include "testing.hpp"

using namespace cyberfluids;

int main() {
    const int nx = 3, ny = 4, nz = 5;
    FlagField flags(nx, ny, nz, CellFlag::Fluid);
    CF_CHECK(flags.ncells() == nx * ny * nz);
    CF_CHECK(flags.count(CellFlag::Fluid) == flags.ncells());
    CF_CHECK(flags.array().nbytes() == flags.ncells());

    flags.set(2, 1, 3, CellFlag::Body);
    CF_CHECK(flags(2, 1, 3) == CellFlag::Body);
    CF_CHECK(flags.count(CellFlag::Body) == 1);

    // A cell index means the same cell in the flags and in the lattice.
    BlockLattice3D<double, descriptors::D3Q19> lattice(nx, ny, nz);
    lattice.populations()(7, flags.index(2, 1, 3)) = 42.0;
    CF_CHECK(lattice.get(2, 1, 3)[7] == 42.0);
    CF_CHECK(flags[flags.index(2, 1, 3)] == CellFlag::Body);

    CF_CHECK(isWet(CellFlag::Interface) && isWet(CellFlag::Fluid) && !isWet(CellFlag::Gas));
    CF_CHECK(isObstacle(CellFlag::Solid) && isObstacle(CellFlag::Body));
    CF_CHECK(!isObstacle(CellFlag::Fluid));

    if (cftest::failures == 0) std::printf("flags: all checks passed\n");
    return cftest::failures;
}
