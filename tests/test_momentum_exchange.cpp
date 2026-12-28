/// Force and torque from momentum exchange, against exact balances:
///   - pressure on a wall that is wet on one side only, and none from density 1;
///   - Poiseuille walls carry the whole body force;
///   - Couette walls carry nu U / H, for a moving and a fixed wall;
///   - interpolated bounce-back puts a wall where it is asked to;
///   - the wind tunnel's obstacle force equals the momentum lost by the flow around it.

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <utility>

#include "cyberfluids/boundary/bounce_back.hpp"
#include "cyberfluids/boundary/momentum_exchange.hpp"
#include "cyberfluids/core/descriptors.hpp"
#include "cyberfluids/core/lattice.hpp"
#include "cyberfluids/dynamics/mrt3d.hpp"
#include "cyberfluids/solver/wind_tunnel3d.hpp"
#include "cyberfluids/timestep/evolve.hpp"
#include "testing.hpp"

using namespace cyberfluids;
using D = descriptors::D3Q19;
using Dyn = ForcedMRTdynamics3D<double, D>;
using Vec = std::array<double, 3>;

namespace {

/// Flow along x between plates in y, periodic in x and z. Fluid cells are y = 0..ny-1;
/// the walls sit a fraction `q` of a link beyond the first and last of them.
struct Channel {
    std::int64_t nx = 3, ny, nz = 4;
    double q, omega, wallSpeed;  // the wall at high y moves along x
    BlockLattice3D<double, D> lattice;
    PopulationField<double, D> before;
    std::shared_ptr<Dyn> dyn;

    Channel(std::int64_t height, double wallQ, double om, double force, double speed)
        : ny(height), q(wallQ), omega(om), wallSpeed(speed), lattice(3, height, 4),
          before(3 * height * 4), dyn(std::make_shared<Dyn>(om, Vec{force, 0, 0})) {
        lattice.attributeDynamics(lattice.getBoundingBox(), dyn);
        for (std::int64_t c = 0; c < lattice.ncells(); ++c)
            for (int i = 0; i < D::q; ++i) lattice.populations()(i, c) = D::t[i];
    }

    std::int64_t index(std::int64_t x, std::int64_t y, std::int64_t z) const {
        return (((x + nx) % nx) * ny + y) * nz + (z + nz) % nz;
    }
    Vec wallVelocity(std::int64_t y) const { return {y >= ny ? wallSpeed : 0.0, 0, 0}; }

    double pull(int i, std::int64_t x, std::int64_t y, std::int64_t z) const {
        const auto& c = D::c[i];
        const std::int64_t sy = y - c[1], here = index(x, y, z);
        if (sy >= 0 && sy < ny) return before(i, index(x - c[0], sy, z - c[2]));
        const int out = D::opposite[i];
        double rho = 0;
        for (int k = 0; k < D::q; ++k) rho += before(k, here);
        return boundary::interpolatedBounceBack(
            q, before(out, here), before(out, index(x + c[0], y + c[1], z + c[2])),
            before(i, here), boundary::movingWallTerm<double, D, 3>(i, rho, wallVelocity(sy)));
    }

    void run(int steps) {
        for (int s = 0; s < steps; ++s) {
            collide(lattice);
            std::swap(lattice.populations(), before);
            for (std::int64_t x = 0; x < nx; ++x)
                for (std::int64_t y = 0; y < ny; ++y)
                    for (std::int64_t z = 0; z < nz; ++z)
                        for (int i = 0; i < D::q; ++i)
                            lattice.populations()(i, index(x, y, z)) = pull(i, x, y, z);
        }
    }

    double ux(std::int64_t y) {
        Vec u{};
        auto cell = lattice.get(1, y, 1);
        dyn->computeVelocity(cell, u);
        return u[0];
    }

    template <class IsBody>
    physics::Wrench wallForce(IsBody isBody, const Vec& about = {}) const {
        return boundary::momentumExchange(
            before, lattice.populations(), {nx, ny, nz}, lattice.getBoundingBox(), about,
            [](auto, auto, auto) { return true; },
            [&](auto, std::int64_t y, auto) { return isBody(y); },
            [&](auto, std::int64_t y, auto, int i) {
                return boundary::WallPoint{q, wallVelocity(y + D::c[i][1])};
            });
    }
    double wallArea() const { return static_cast<double>(nx * nz); }
};

void testPressure() {
    // Water at rest against a flat wall, dry on its other side.
    for (const double excess : {0.0, 0.01}) {
        double normal = 0;
        for (int i = 1; i < D::q; ++i)
            if (D::c[i][1] < 0) {
                const double f = D::t[i] * (1 + excess);
                normal += boundary::linkForce<D>(i, f, f)[1];
            }
        CF_CHECK_CLOSE(normal, -excess / 3, 1e-15);  // p = cs2 (rho - 1), per unit area
    }
}

void testWrench() {
    physics::Wrench w;
    w.add({0, 0, 2}, {3, 0, 0});  // x cross z = -y
    CF_CHECK_CLOSE(w.torque[1], -6.0, 1e-15);
    w.add({0, 5, 0}, {1, 0, 0});  // x cross y = z
    CF_CHECK_CLOSE(w.torque[2], 5.0, 1e-15);
    CF_CHECK_CLOSE(w.force[1], 5.0, 1e-15);
}

void testPoiseuille() {
    const double force = 1e-6;
    Channel channel(12, 0.5, 1.0, force, 0.0);
    channel.run(6000);
    const double bodyForce = force * static_cast<double>(channel.lattice.ncells());
    const auto isWall = [&](std::int64_t y) { return y < 0 || y >= channel.ny; };
    const auto both = channel.wallForce(isWall);
    CF_CHECK_CLOSE(both.force[0] / bodyForce, 1.0, 1e-6);
    CF_CHECK_CLOSE(both.force[1], 0.0, 1e-14);
    CF_CHECK_CLOSE(both.force[2], 0.0, 1e-14);

    // Each wall takes half.
    const auto low = channel.wallForce([](std::int64_t y) { return y < 0; });
    CF_CHECK_CLOSE(low.force[0] / bodyForce, 0.5, 1e-6);
}

void testCouette() {
    const double speed = 0.02, omega = 1.0;
    Channel channel(10, 0.5, omega, 0.0, speed);
    channel.run(6000);
    const double shear = Dyn::kinematicViscosity(omega) * speed / 10 * channel.wallArea();
    const auto moving = channel.wallForce([&](std::int64_t y) { return y >= channel.ny; });
    const auto fixed = channel.wallForce([](std::int64_t y) { return y < 0; });
    CF_CHECK_CLOSE(moving.force[0] / -shear, 1.0, 1e-3);
    CF_CHECK_CLOSE(fixed.force[0] / shear, 1.0, 1e-3);
}

/// Largest error of the velocity profile, relative to its peak, against the parabola
/// between walls a fraction `trueQ` of a link away.
double profileError(std::int64_t ny, double q, double trueQ) {
    const double force = 1e-6, omega = 1.0;
    Channel channel(ny, q, omega, force, 0.0);
    channel.run(static_cast<int>(60 * ny * ny));
    const double height = static_cast<double>(ny - 1) + 2 * trueQ, nu = Dyn::kinematicViscosity(omega);
    double worst = 0;
    for (std::int64_t y = 0; y < ny; ++y) {
        const double d = static_cast<double>(y) + trueQ;
        worst = std::max(worst, std::fabs(channel.ux(y) - force / (2 * nu) * d * (height - d)));
    }
    return worst / (force * height * height / (8 * nu));
}

void testInterpolatedWall() {
    CF_CHECK_CLOSE(boundary::linkFraction(0.3, -0.7), 0.3, 1e-15);
    for (const double q : {0.1, 0.3, 0.7, 1.0}) {
        const double coarse = profileError(8, q, q), fine = profileError(16, q, q);
        CF_CHECK(fine < 0.01);
        CF_CHECK(fine < 0.35 * coarse);              // second order
        CF_CHECK(profileError(16, q, 0.5) > 0.03);  // the test can tell the walls apart
    }
}

/// Collision and streaming conserve momentum and angular momentum, so once the flow is
/// steady, what enters a box around the sphere must all end up in the sphere. The sphere is
/// off-centre, so there is lift and torque to compare as well as drag.
void testWindTunnel(bool sharp, int cy) {
    const std::int64_t nx = 36, ny = 21, nz = 21;
    const auto makeTunnel = [&] {
        solver::WindTunnel3D<> t(nx, ny, nz, 1.6, 0.05);
        t.setObstacleSphere(13, cy, 10, 3.4, sharp);
        return t;
    };
    auto tunnel = makeTunnel();
    CF_CHECK(tunnel.obstacleForce().force[0] == 0.0);  // nothing computed yet
    tunnel.run(3999);

    // Redo the last collision in a copy, to see the state before streaming.
    auto copy = makeTunnel();
    copy.lattice().populations().array() = tunnel.lattice().populations().array().copy();
    collide(copy.lattice());
    tunnel.run(1);

    const auto inBox = [](std::int64_t x, std::int64_t y, std::int64_t z) {
        return x >= 7 && x <= 21 && y >= 2 && y <= 18 && z >= 3 && z <= 17;
    };
    const Vec about{13, 5, 10};
    const auto balance = boundary::momentumExchange(
        copy.lattice().populations(), tunnel.lattice().populations(), {nx, ny, nz},
        Box<3>{{1, 1, 1}, {nx - 2, ny - 2, nz - 2}}, about,
        [&](auto x, auto y, auto z) { return !inBox(x, y, z); }, inBox);
    const auto w = tunnel.obstacleForce(about);

    const double drag = w.force[0];
    CF_CHECK(drag > 0);
    for (int a = 0; a < 3; ++a) {
        CF_CHECK_CLOSE(balance.force[a] / drag, w.force[a] / drag, 1e-5);
        CF_CHECK_CLOSE(balance.torque[a] / drag, w.torque[a] / drag, 1e-4);
    }
    const bool centred = cy == 10;
    CF_CHECK((std::fabs(w.force[1] / drag) < 1e-9) == centred);
    CF_CHECK_CLOSE(w.force[2] / drag, 0.0, 1e-9);
    if (centred) CF_CHECK_CLOSE(w.torque[2] / drag, -5.0, 1e-9);  // drag, 5 cells off the axis
}

}  // namespace

int main() {
    testPressure();
    testWrench();
    testPoiseuille();
    testCouette();
    testInterpolatedWall();
    testWindTunnel(/*sharp=*/true, 10);
    testWindTunnel(/*sharp=*/true, 8);
    testWindTunnel(/*sharp=*/false, 8);
    if (cftest::failures == 0) std::printf("momentum_exchange: all checks passed\n");
    return cftest::failures;
}
