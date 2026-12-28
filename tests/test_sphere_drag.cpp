/// Drag of a sphere at Re = 100 with interpolated bounce-back, against the
/// Schiller-Naumann correlation (Cd = 1.09). The flow is symmetric about two planes at this
/// Reynolds number, so only a quarter is simulated, with free-slip planes at the cuts.
///
/// By default this checks, in a domain of 12 x 8 x 8 diameters, that the error shrinks as the
/// grid is refined. The full check, too slow for CI, uses 24 x 16 x 16 diameters and must be
/// within 5%:
///
///     test_sphere_drag full [cells per diameter = 12]

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "cyberfluids/backend/backend.hpp"
#include "cyberfluids/boundary/free_slip.hpp"
#include "cyberfluids/boundary/momentum_exchange.hpp"
#include "cyberfluids/core/descriptors.hpp"
#include "cyberfluids/core/populations.hpp"
#include "cyberfluids/dynamics/bgk.hpp"
#include "cyberfluids/geometry/voxel_field.hpp"
#include "testing.hpp"

using namespace cyberfluids;
using D = descriptors::D3Q19;
using Bgk = BGKdynamics<double, D>;
using Index = std::array<std::int64_t, 3>;

namespace {

class QuarterSphereFlow {
public:
    /// The domain is `length` x `length`*2/3 x `length`*2/3 diameters, sphere at a third.
    QuarterSphereFlow(int diameter, int length, double reynolds, double speed)
        : diameter_(diameter), speed_(speed),
          n_{length * diameter, length * diameter / 3, length * diameter / 3},
          omega_(1 / (3 * speed * diameter / reynolds + 0.5)),
          // The symmetry planes are half a cell below y = 0 and z = 0.
          sphere_{{double(n_[1]), -0.5, -0.5}, diameter / 2.0},
          f_(n_[0] * n_[1] * n_[2]), post_(f_.ncells()), solid_(f_.ncells()) {
        for (std::int64_t c = 0; c < f_.ncells(); ++c) {
            solid_[c] = distance(position(c)) < 0;
            for (int i = 0; i < D::q; ++i) f_(i, c) = solid_[c] ? D::t[i] : freeStream(i);
        }
    }

    void run(int steps) {
        for (int s = 0; s < steps; ++s) {
            backend::Default::forEachIndex(f_.ncells(), [this](std::int64_t c) { collide(c); });
            backend::Default::forEachIndex(f_.ncells(), [this](std::int64_t c) { stream(c); });
        }
    }

    double dragCoefficient() const {
        const int r = diameter_ / 2 + 2;
        const std::int64_t cx = n_[1];
        const auto wrench = boundary::momentumExchange(
            post_, f_, n_, Box<3>{{cx - r, 0, 0}, {cx + r, r, r}}, {},
            [this](auto x, auto y, auto z) { return !solid_[index({x, y, z})]; },
            [this](auto x, auto y, auto z) {
                // Links that cross a symmetry plane belong to the mirror images.
                return y >= 0 && z >= 0 && solid_[index({x, y, z})];
            });
        const double area = M_PI / 4 * diameter_ * diameter_;
        return 4 * (wrench.force[0] + crossingForce(r)) / (0.5 * speed_ * speed_ * area);
    }

private:
    std::int64_t index(const Index& p) const { return (p[0] * n_[1] + p[1]) * n_[2] + p[2]; }
    Index position(std::int64_t c) const {
        return {c / (n_[1] * n_[2]), (c / n_[2]) % n_[1], c % n_[2]};
    }
    double distance(const Index& p) const {
        return sphere_.sdf(double(p[0]), double(p[1]), double(p[2]));
    }
    double freeStream(int i) const {
        return Bgk::equilibrium(i, 1.0, {speed_, 0, 0}, speed_ * speed_);
    }

    /// Links from a cell beside a symmetry plane into the mirrored half of the sphere.
    double crossingForce(int r) const {
        double fx = 0;
        const std::int64_t cx = n_[1];
        for (std::int64_t x = cx - r; x <= cx + r; ++x)
            for (std::int64_t y = 0; y <= r; ++y)
                for (std::int64_t z = 0; z <= r; ++z) {
                    if ((y > 0 && z > 0) || solid_[index({x, y, z})]) continue;
                    for (int i = 1; i < D::q; ++i) {
                        Index p{x + D::c[i][0], y + D::c[i][1], z + D::c[i][2]};
                        if (p[1] >= 0 && p[2] >= 0) continue;
                        int mirrored = i;
                        for (int a = 1; a < 3; ++a)
                            boundary::reflectFreeSlip<D>(a, n_[a], p[a], mirrored);
                        if (!solid_[index(p)]) continue;
                        const std::int64_t c = index({x, y, z});
                        fx += boundary::linkForce<D>(i, post_(i, c), f_(D::opposite[i], c))[0];
                    }
                }
        return fx;
    }

    void collide(std::int64_t c) {
        if (solid_[c]) return;
        double rho = 0;
        std::array<double, 3> u{};
        for (int i = 0; i < D::q; ++i) {
            rho += f_(i, c);
            for (int a = 0; a < 3; ++a) u[a] += f_(i, c) * D::c[i][a];
        }
        for (double& v : u) v /= rho;
        const double uSqr = u[0] * u[0] + u[1] * u[1] + u[2] * u[2];
        for (int i = 0; i < D::q; ++i)
            post_(i, c) = f_(i, c) - omega_ * (f_(i, c) - Bgk::equilibrium(i, rho, u, uSqr));
    }

    void stream(std::int64_t c) {
        if (solid_[c]) return;
        Index p = position(c);
        if (p[0] == 0 || p[1] == n_[1] - 1 || p[2] == n_[2] - 1) {
            for (int i = 0; i < D::q; ++i) f_(i, c) = freeStream(i);
            return;
        }
        if (p[0] == n_[0] - 1) --p[0];  // zero-gradient outlet
        for (int i = 0; i < D::q; ++i) f_(i, c) = pull(i, p);
    }

    double pull(int i, const Index& p) const {
        int from = i;
        const std::int64_t source = neighbour(p, D::opposite[i], from);
        if (!solid_[source]) return post_(from, source);
        // The wall lies between here and the source.
        const int out = D::opposite[i];
        const Index wall{p[0] + D::c[out][0], p[1] + D::c[out][1], p[2] + D::c[out][2]};
        const double q = boundary::linkFraction(distance(p), distance(wall));
        int behindDirection = out;
        const std::int64_t behind = neighbour(p, i, behindDirection);
        const std::int64_t here = index(p);
        return boundary::interpolatedBounceBack(q, post_(out, here), post_(behindDirection, behind),
                                                post_(i, here));
    }

    /// Cell one link away along `direction`, mirrored at the symmetry planes together with
    /// the population index `i`.
    std::int64_t neighbour(const Index& p, int direction, int& i) const {
        Index s{p[0] + D::c[direction][0], p[1] + D::c[direction][1], p[2] + D::c[direction][2]};
        for (int a = 1; a < 3; ++a) boundary::reflectFreeSlip<D>(a, n_[a], s[a], i);
        return index(s);
    }

    int diameter_;
    double speed_;
    Index n_;
    double omega_;
    geometry::Sphere sphere_;
    PopulationField<double, D> f_, post_;
    std::vector<char> solid_;
};

/// Relative drag error once the flow has travelled `travel` diameters.
double dragError(int diameter, int length, int travel) {
    const double reynolds = 100, speed = 0.1;
    const double reference = 24 / reynolds * (1 + 0.15 * std::pow(reynolds, 0.687));
    QuarterSphereFlow flow(diameter, length, reynolds, speed);
    flow.run(static_cast<int>(travel * diameter / speed));
    const double drag = flow.dragCoefficient();
    std::printf("%d cells per diameter: Cd = %.4f, reference %.4f (%+.1f%%)\n", diameter, drag,
                reference, 100 * (drag / reference - 1));
    return drag / reference - 1;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "full") {
        CF_CHECK_CLOSE(dragError(argc > 2 ? std::atoi(argv[2]) : 12, 24, 25), 0.0, 0.05);
    } else {
        // The walls of the small domain are close enough to add a few percent of drag.
        const double coarse = dragError(6, 12, 12), fine = dragError(9, 12, 12);
        CF_CHECK_CLOSE(fine, 0.0, 0.12);
        CF_CHECK(std::fabs(fine) < 0.5 * std::fabs(coarse));
    }
    if (cftest::failures == 0) std::printf("sphere_drag: all checks passed\n");
    return cftest::failures;
}
