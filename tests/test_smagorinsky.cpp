/// Smagorinsky LES on D3Q19 MRT:
///   - Cs = 0 is ForcedMRTdynamics3D bit for bit;
///   - uniform shear gives nu_t = Cs^2 |S|, measured from the wall force as well as from
///     the local relaxation rate;
///   - a body force alone, without shear, adds no eddy viscosity;
///   - a cavity at tau0 - 0.5 = 3e-4 stays finite.
///
/// The cavity runs for 10,000 steps here; `test_smagorinsky full` runs 100,000.

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>

#include "cyberfluids/boundary/bounce_back.hpp"
#include "cyberfluids/core/descriptors.hpp"
#include "cyberfluids/core/lattice.hpp"
#include "cyberfluids/dynamics/smagorinsky.hpp"
#include "cyberfluids/solver/lid_driven_cavity.hpp"
#include "cyberfluids/timestep/evolve.hpp"
#include "testing.hpp"

using namespace cyberfluids;
using D = descriptors::D3Q19;
using Les = SmagorinskyMRTdynamics3D<double, D>;
using Mrt = ForcedMRTdynamics3D<double, D>;
using Vec = std::array<double, 3>;

namespace {

/// The relaxation rate the model picks for a cell.
double localOmega(const Les& les, const Cell<double, D>& cell) {
    const Vec F = les.force();
    Vec u{};
    les.computeVelocity(cell, u);
    const double rho = les.computeDensity(cell);
    std::array<double, 19> feq{}, source{};
    for (int i = 0; i < 19; ++i) {
        feq[i] = les.computeEquilibrium(i, rho, u, u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        double cu = 0;
        for (int a = 0; a < 3; ++a) cu += D::c[i][a] * u[a];
        for (int a = 0; a < 3; ++a)
            source[i] += D::t[i] * (3 * (D::c[i][a] - u[a]) + 9 * cu * D::c[i][a]) * F[a];
    }
    std::array<double, 19> n{};
    for (int i = 0; i < 19; ++i) n[i] = cell[i] - feq[i] + 0.5 * source[i];
    return les.effectiveOmega(rho, n);
}

void testZeroConstant() {
    const Vec force{1e-4, -5e-5, 2e-5};
    for (const double omega : {0.6, 1.3, 1.9988}) {
        BlockLattice3D<double, D> a(1, 1, 1), b(1, 1, 1);
        for (int i = 0; i < 19; ++i)
            a.populations()(i, 0) = b.populations()(i, 0) =
                D::t[i] * (1.0 + 0.03 * (i - 9) + 0.001 * i * i);
        auto ca = a.get(0, 0, 0), cb = b.get(0, 0, 0);
        Les(omega, force, 0.0).collide(ca);
        Mrt(omega, force).collide(cb);
        for (int i = 0; i < 19; ++i) CF_CHECK(a.populations()(i, 0) == b.populations()(i, 0));
    }
}

/// Couette flow: the strain rate is the same everywhere, so the eddy viscosity is too.
void testUniformShear() {
    const std::int64_t ny = 12;
    const double speed = 0.1, omega = 1.9, cs = 0.3;
    auto les = std::make_shared<Les>(omega, Vec{}, cs);
    BlockLattice3D<double, D> lattice(1, ny, 1);
    PopulationField<double, D> next(ny);
    lattice.attributeDynamics(lattice.getBoundingBox(), les);
    // Start from the expected profile; the stress settles quickly.
    for (std::int64_t y = 0; y < ny; ++y) {
        const Vec u{speed * (double(y) + 0.5) / ny, 0, 0};
        for (int i = 0; i < 19; ++i)
            lattice.populations()(i, y) = les->computeEquilibrium(i, 1.0, u, u[0] * u[0]);
    }
    double wallForce = 0;
    for (int s = 0; s < 20000; ++s) {
        collide(lattice);
        const auto& f = lattice.populations();
        wallForce = 0;
        for (std::int64_t y = 0; y < ny; ++y)
            for (int i = 0; i < 19; ++i) {
                const std::int64_t from = y - D::c[i][1];
                if (from >= 0 && from < ny) {
                    next(i, y) = f(i, from);
                    continue;
                }
                const Vec wall{from < 0 ? 0.0 : speed, 0, 0};
                next(i, y) = boundary::noSlipReflected(f, i, y) +
                             boundary::movingWallTerm<double, D, 3>(i, 1.0, wall);
                if (from < 0) wallForce -= D::c[i][0] * (f(D::opposite[i], y) + next(i, y));
            }
        std::swap(lattice.populations(), next);
    }
    const double shear = speed / ny;  // |S| = sqrt(2 S:S) = du/dy
    const double expected = cs * cs * shear;
    const double molecular = Les::kinematicViscosity(omega);
    CF_CHECK(expected > 0.05 * molecular);  // large enough to be measured
    for (std::int64_t y = 0; y < ny; ++y) {
        const double nu = Les::kinematicViscosity(localOmega(*les, lattice.get(0, y, 0)));
        CF_CHECK_CLOSE((nu - molecular) / expected, 1.0, 0.01);
    }
    CF_CHECK_CLOSE((wallForce / shear - molecular) / expected, 1.0, 0.01);
}

/// A uniform force on a periodic box accelerates it as a whole. Nothing is sheared.
void testForceAlone() {
    const double omega = 1.9;
    auto les = std::make_shared<Les>(omega, Vec{4e-4, 2e-4, -6e-4}, 0.3);
    BlockLattice3D<double, D> lattice(2, 2, 2);
    PopulationField<double, D> scratch(8);
    lattice.attributeDynamics(lattice.getBoundingBox(), les);
    for (std::int64_t c = 0; c < 8; ++c)
        for (int i = 0; i < 19; ++i) lattice.populations()(i, c) = D::t[i];
    for (int s = 0; s < 150; ++s) collideAndStream(lattice, scratch);
    const auto cell = lattice.get(0, 0, 0);
    Vec u{};
    les->computeVelocity(cell, u);
    CF_CHECK_CLOSE(u[0], 4e-4 * 150, 1e-3);
    const double eddy =
        Les::kinematicViscosity(localOmega(*les, cell)) - Les::kinematicViscosity(omega);
    CF_CHECK_CLOSE(eddy / Les::kinematicViscosity(omega), 0.0, 1e-9);
}

/// Fastest speed in a cavity at tau0 - 0.5 = 3e-4, or NaN once it has blown up.
template <class Dyn>
double cavityTopSpeed(std::shared_ptr<Dyn> dyn, int steps) {
    const std::int64_t n = 16;
    solver::LidDrivenCavity3D<> cavity(n, n, n, dyn->getOmega(), 0.1);
    cavity.lattice().attributeDynamics(cavity.lattice().getBoundingBox(), dyn);
    cavity.run(steps);
    double top = 0;
    for (std::int64_t c = 0; c < n * n * n; ++c) {
        const auto u = cavity.velocity(c / (n * n), (c / n) % n, c % n);
        const double speed = std::hypot(u[0], u[1], u[2]);
        if (!std::isfinite(speed)) return speed;
        top = std::max(top, speed);
    }
    return top;
}

void testCavity(int steps) {
    const double omega = 1 / (0.5 + 3e-4);
    const double top = cavityTopSpeed(std::make_shared<Les>(omega), steps);
    std::printf("cavity after %d steps: fastest cell %.4f with LES, %.4f without\n", steps, top,
                cavityTopSpeed(std::make_shared<Mrt>(omega, Vec{}), 10000));
    CF_CHECK(std::isfinite(top));
    CF_CHECK(top > 0.02 && top < 0.15);  // moving, and not faster than the lid allows
}

}  // namespace

int main(int argc, char** argv) {
    const bool full = argc > 1 && std::string(argv[1]) == "full";
    testZeroConstant();
    testUniformShear();
    testForceAlone();
    testCavity(full ? 100000 : 10000);
    if (cftest::failures == 0) std::printf("smagorinsky: all checks passed\n");
    return cftest::failures;
}
