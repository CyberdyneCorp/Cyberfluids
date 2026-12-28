/// Guarded (CYBERFLUIDS_GEOMETRY=ON) round-trip through CyberMeshGenerator:
///   - a known unit-cube STL voxelizes to the correct volume (within a few %),
///     confirming the STL reader + voxelizer + x-fastest->z-fastest re-index;
///   - the Stanford bunny loads and voxelizes to a sane non-empty grid.
/// CF_CUBE_STL / CF_BUNNY_STL are provided by the CMake test registration.

#include <cmath>
#include <cstdio>

#include "cyberfluids/geometry/cmg_loader.hpp"
#include "testing.hpp"

using cyberfluids::geometry::GeometryError;
using cyberfluids::geometry::loadAndVoxelize;
using cyberfluids::geometry::VoxelField;

int main() {
    // ---- Unit cube: voxel volume matches L^3 = 1. --------------------------
    {
        const VoxelField f = loadAndVoxelize(CF_CUBE_STL, 32, 1);
        CF_CHECK(f.nx > 0 && f.ny > 0 && f.nz > 0);
        CF_CHECK(static_cast<std::int64_t>(f.distance.size()) == f.cellCount());
        const double vol = static_cast<double>(f.solidCellCount()) * f.spacing * f.spacing * f.spacing;
        CF_CHECK(std::fabs(vol - 1.0) / 1.0 < 0.05);  // exact cube volume is 1
    }

    // ---- Asymmetric box (4x1x1): CMG derives asymmetric grid dims from the
    // bbox. (The x-fastest->z-fastest re-index correctness is covered by the
    // always-on fromXFastest unit test in test_voxelize_sphere, which a transpose
    // provably fails; here we just confirm the loader handles a non-cubic mesh.)
    {
        const VoxelField f = loadAndVoxelize(CF_XLONG_STL, 40, 1);
        CF_CHECK(f.solidCellCount() > 0);
        CF_CHECK(f.nx > 2 * f.nz);  // 4:1 x:z aspect ratio preserved in the grid
    }

    // ---- Given cell size: exact spacing, full cover and the right volume, for a
    // size that divides the 4x1x1 box and one that does not. ------------------
    for (const double spacing : {0.05, 0.07}) {
        const VoxelField f = loadAndVoxelize(CF_XLONG_STL, {.spacing = spacing, .pad = 2});
        CF_CHECK(f.spacing == spacing);
        CF_CHECK(f.nx == static_cast<int>(std::ceil(4.0 / spacing - 1e-6)) + 4);
        CF_CHECK(f.origin[0] - spacing / 2 <= 0.0);
        CF_CHECK(f.origin[0] + (f.nx - 0.5) * spacing >= 4.0);
        // The stored distances must belong to the stated cell centres.
        const int x = f.nx / 2, z = f.nz / 2;
        const double toFace = -(f.origin[1] + 2 * spacing);  // y = 0 face, from cell y = 2
        CF_CHECK_CLOSE(f.distance[static_cast<std::size_t>(f.index(x, 2, z))], toFace, 1e-5);
        const double vol = static_cast<double>(f.solidCellCount()) * std::pow(spacing, 3);
        CF_CHECK_CLOSE(vol / 4.0, 1.0, 0.15);
    }
    CF_CHECK(loadAndVoxelize(CF_XLONG_STL, {.spacing = 0.05}).nx == 80 + 2);
    for (const double bad : {0.0, -1.0, std::nan("")}) {
        bool rejected = false;
        try {
            loadAndVoxelize(CF_CUBE_STL, {.spacing = bad});
        } catch (const GeometryError&) {
            rejected = true;
        }
        CF_CHECK(rejected);
    }

    // ---- Stanford bunny: loads and produces a non-empty solid. -------------
    {
        const VoxelField f = loadAndVoxelize(CF_BUNNY_STL, 32, 2);
        CF_CHECK(f.nx > 0 && f.ny > 0 && f.nz > 0);
        CF_CHECK(static_cast<std::int64_t>(f.distance.size()) == f.cellCount());
        CF_CHECK(f.solidCellCount() > 0);  // watertight mesh has interior
    }

    if (cftest::failures == 0) std::printf("cmg_roundtrip: all checks passed\n");
    return cftest::failures;
}
