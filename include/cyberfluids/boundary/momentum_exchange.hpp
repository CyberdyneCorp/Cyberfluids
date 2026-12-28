#pragma once

#include <array>
#include <cstdint>

#include "cyberfluids/core/descriptor.hpp"
#include "cyberfluids/core/geometry.hpp"
#include "cyberfluids/core/populations.hpp"
#include "cyberfluids/physics/wrench.hpp"

namespace cyberfluids::boundary {

/// Where a fluid-solid link meets the wall, and how the wall moves there.
struct WallPoint {
    double q = 0.5;  ///< distance from the fluid cell to the wall, as a fraction of the link
    std::array<double, 3> velocity{};
};

/// Wall distance along a link from the signed distances at its fluid end (>= 0) and
/// solid end (< 0).
inline double linkFraction(double phiFluid, double phiSolid) {
    return phiFluid / (phiFluid - phiSolid);
}

/// Interpolated bounce-back (Bouzidi, Firdaouss & Lallemand 2001, linear): the
/// population that returns to a fluid cell along `opposite[i]`, for a wall at fraction
/// `q` of the link in direction `i`. All populations are post-collision:
/// `outgoing` = f_i here, `behind` = f_i one cell further from the wall, `returning` =
/// f_opposite(i) here. `wallTerm` is `movingWallTerm(opposite[i], ...)`, or 0 for a
/// wall at rest. With q = 1/2 this is halfway bounce-back.
template <class T>
T interpolatedBounceBack(T q, T outgoing, T behind, T returning, T wallTerm = T(0)) {
    if (q < T(0.5)) return T(2) * q * outgoing + (T(1) - T(2) * q) * behind + wallTerm;
    const T w = T(1) / (T(2) * q);
    return w * (outgoing + wallTerm) + (T(1) - w) * returning;
}

/// Momentum passed to the wall by one link in one step, in the Galilean-invariant form
/// of Wen et al. (2014). `outgoing` is the population that left the fluid along `i` and
/// `incoming` the one that came back along `opposite[i]`.
///
/// The rest weights are subtracted from both, which removes the pressure of lattice
/// density 1. It would cancel around a closed, fully wetted body, but not around one that
/// is only partly in the water.
template <LatticeDescriptor Descriptor>
std::array<double, 3> linkForce(int i, double outgoing, double incoming,
                                const std::array<double, 3>& wallVelocity = {}) {
    const double out = outgoing - Descriptor::t[i], in = incoming - Descriptor::t[i];
    std::array<double, 3> f{};
    for (int a = 0; a < 3; ++a) {
        const double c = Descriptor::c[i][a];
        f[a] = (c - wallVelocity[a]) * out + (c + wallVelocity[a]) * in;
    }
    return f;
}

/// Force and torque on a body during one step, summed over every link from a fluid cell
/// in `region` to a cell of the body. Lattice units; the torque is about `about`, in cell
/// coordinates.
///
/// - `before`: populations after collision, before streaming.
/// - `after`: populations after streaming, including any bounce-back.
/// - `isFluid(x, y, z)`: whether to count links starting at a cell of `region`.
/// - `isBody(x, y, z)`: whether a neighbour belongs to the body. It is also called with
///   coordinates outside the lattice, which the caller may wrap or reject.
/// - `wallAt(x, y, z, i)`: the WallPoint on link `i` of a fluid cell.
///
/// It only compares what crossed the surface, so it works however the wall is
/// implemented. See openspec/specs/boundary-conditions/spec.md.
template <class T, LatticeDescriptor Descriptor, class IsFluid, class IsBody, class WallAt>
physics::Wrench momentumExchange(const PopulationField<T, Descriptor>& before,
                                 const PopulationField<T, Descriptor>& after,
                                 const std::array<std::int64_t, 3>& extent, const Box<3>& region,
                                 const std::array<double, 3>& about, IsFluid isFluid,
                                 IsBody isBody, WallAt wallAt) {
    static_assert(Descriptor::d == 3);
    physics::Wrench total;
    const auto addCell = [&](std::int64_t x, std::int64_t y, std::int64_t z) {
        const std::int64_t cell = (x * extent[1] + y) * extent[2] + z;
        for (int i = 1; i < Descriptor::q; ++i) {
            const auto& c = Descriptor::c[i];
            if (!isBody(x + c[0], y + c[1], z + c[2])) continue;
            const WallPoint wall = wallAt(x, y, z, i);
            total.add(linkForce<Descriptor>(i, before(i, cell),
                                            after(Descriptor::opposite[i], cell), wall.velocity),
                      {x + wall.q * c[0] - about[0], y + wall.q * c[1] - about[1],
                       z + wall.q * c[2] - about[2]});
        }
    };
    for (std::int64_t x = region.lo[0]; x <= region.hi[0]; ++x)
        for (std::int64_t y = region.lo[1]; y <= region.hi[1]; ++y)
            for (std::int64_t z = region.lo[2]; z <= region.hi[2]; ++z)
                if (isFluid(x, y, z)) addCell(x, y, z);
    return total;
}

/// As above for walls at rest, halfway along each link.
template <class T, LatticeDescriptor Descriptor, class IsFluid, class IsBody>
physics::Wrench momentumExchange(const PopulationField<T, Descriptor>& before,
                                 const PopulationField<T, Descriptor>& after,
                                 const std::array<std::int64_t, 3>& extent, const Box<3>& region,
                                 const std::array<double, 3>& about, IsFluid isFluid,
                                 IsBody isBody) {
    return momentumExchange(before, after, extent, region, about, isFluid, isBody,
                            [](auto, auto, auto, int) { return WallPoint{}; });
}

}  // namespace cyberfluids::boundary
