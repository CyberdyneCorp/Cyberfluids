/// Cylinder and RevolvedProfile: exact distances at hand-checked points, agreement
/// between the two, and the displaced volume of the wave-tank buoy.

#include <array>
#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "cyberfluids/geometry/voxel_field.hpp"
#include "testing.hpp"

using namespace cyberfluids::geometry;

namespace {
void testCylinder() {
    const Cylinder c{.axis = 2, .center = {1, 2, 3}, .radius = 2.0, .halfLength = 1.5};
    CF_CHECK_CLOSE(c.sdf(1, 2, 3), -1.5, 1e-12);              // centre: the caps are nearest
    CF_CHECK_CLOSE(c.sdf(2.9, 2, 3), -0.1, 1e-12);            // just inside the side
    CF_CHECK_CLOSE(c.sdf(1, 6, 3), 2.0, 1e-12);               // beside
    CF_CHECK_CLOSE(c.sdf(1, 2, 5), 0.5, 1e-12);               // above
    CF_CHECK_CLOSE(c.sdf(1 + 2 + 3, 2, 3 + 1.5 + 4), 5.0, 1e-12);  // off the rim: 3-4-5

    // The same cylinder along each axis.
    CF_CHECK_CLOSE((Cylinder{.axis = 0, .radius = 2, .halfLength = 1}.sdf(3, 0, 0)), 2.0, 1e-12);
    CF_CHECK_CLOSE((Cylinder{.axis = 1, .radius = 2, .halfLength = 1}.sdf(0, 3, 0)), 2.0, 1e-12);
}

void testProfileMatchesCylinder() {
    const Cylinder c{.axis = 2, .center = {0, 0, 1}, .radius = 2.0, .halfLength = 1.0};
    const RevolvedProfile p({0, 0, 0}, {{2, 0}, {2, 2}});
    double worst = 0;
    for (double x = -3.05; x < 3.1; x += 0.3)
        for (double y = -3.05; y < 3.1; y += 0.3)
            for (double z = -1.03; z < 3.1; z += 0.3)
                worst = std::max(worst, std::fabs(c.sdf(x, y, z) - p.sdf(x, y, z)));
    CF_CHECK_CLOSE(worst, 0.0, 1e-12);
}

/// Cone from radius 0.52 m to 3.5 m over 0.9 m, then a cylinder. At a draft of
/// 1.495 m it displaces 36.4 m^3.
void testBuoyVolume() {
    const RevolvedProfile hull({0, 0, 0}, {{0.52, 0.0}, {3.5, 0.9}, {3.5, 4.0}});
    CF_CHECK_CLOSE(hull.sdf(0, 0, -1), 1.0, 1e-12);
    CF_CHECK_CLOSE(hull.sdf(0, 4.5, 2), 1.0, 1e-12);

    const double h = 0.05, draft = 1.495;
    const int n = 144, nz = 32;
    const auto f = voxelizeImplicit(n, n, nz, h, {(1 - n) * h / 2, (1 - n) * h / 2, h / 2}, hull);
    double volume = 0;
    for (int x = 0; x < n; ++x)
        for (int y = 0; y < n; ++y)
            for (int z = 0; z < nz; ++z)
                if (f.distance[static_cast<std::size_t>(f.index(x, y, z))] < 0)
                    volume += h * h * std::clamp(draft - z * h, 0.0, h);
    const double cone = M_PI * 0.9 / 3 * (0.52 * 0.52 + 0.52 * 3.5 + 3.5 * 3.5);
    const double exact = cone + M_PI * 3.5 * 3.5 * (draft - 0.9);
    CF_CHECK_CLOSE(exact, 36.4, 0.05);
    CF_CHECK_CLOSE(volume / exact, 1.0, 0.005);
}

void testInvalidProfiles() {
    int rejected = 0;
    for (const auto& corners : {std::vector<std::array<double, 2>>{{1, 0}},
                                std::vector<std::array<double, 2>>{{1, 0}, {-1, 1}}}) {
        try {
            RevolvedProfile({0, 0, 0}, corners);
        } catch (const std::invalid_argument&) {
            ++rejected;
        }
    }
    CF_CHECK(rejected == 2);
}
}  // namespace

int main() {
    testCylinder();
    testProfileMatchesCylinder();
    testBuoyVolume();
    testInvalidProfiles();
    if (cftest::failures == 0) std::printf("primitives: all checks passed\n");
    return cftest::failures;
}
