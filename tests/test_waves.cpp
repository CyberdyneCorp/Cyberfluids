/// Stokes wave theory: the formulas must satisfy the equations they solve.

#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "cyberfluids/physics/waves.hpp"
#include "testing.hpp"

using cyberfluids::physics::IrregularSea;
using cyberfluids::physics::StokesWave;

namespace {

StokesWave::Parameters sea(double height, int order) {
    return {.height = height, .period = 7, .depth = 13.6, .gravity = 9.81, .order = order};
}

void testDispersion() {
    const StokesWave wave(sea(1.4, 2));
    CF_CHECK_CLOSE(wave.wavelength(), 65.87, 0.01);  // issue #12 quotes 65.9 m and 9.41 m/s
    CF_CHECK_CLOSE(wave.phaseSpeed(), 9.41, 0.005);
    for (const double depth : {0.1, 5.0, 1000.0}) {
        auto p = sea(0.01, 1);
        p.depth = depth;
        const StokesWave w(p);
        const double k = w.wavenumber(), omega = w.angularFrequency();
        CF_CHECK_CLOSE(9.81 * k * std::tanh(k * depth) / (omega * omega), 1.0, 1e-12);
    }
}

/// Largest error of the two surface conditions, over one wavelength: the pressure is zero,
/// and the surface moves with the water.
double surfaceError(double height, int order) {
    const StokesWave wave(sea(height, order));
    const double t = 1.3, d = 1e-4;
    double worst = 0;
    for (double x = 0; x < wave.wavelength(); x += 1) {
        const double eta = wave.elevation(x, t);
        const auto s = wave.at(x, eta, t);
        const double etaT = (wave.elevation(x, t + d) - wave.elevation(x, t - d)) / (2 * d);
        const double etaX = (wave.elevation(x + d, t) - wave.elevation(x - d, t)) / (2 * d);
        worst = std::max({worst, std::fabs(s.pressure) / 9.81, std::fabs(etaT + s.u * etaX - s.w)});
    }
    return worst;
}

void testSurfaceConditions() {
    // Halving the height divides the error by 4 at first order and by 8 at second.
    CF_CHECK_CLOSE(surfaceError(0.2, 1) / surfaceError(0.1, 1), 4.0, 0.2);
    CF_CHECK_CLOSE(surfaceError(0.2, 2) / surfaceError(0.1, 2), 8.0, 0.4);
    CF_CHECK(surfaceError(1.4, 2) < 0.3 * surfaceError(1.4, 1));
}

void testInterior() {
    const StokesWave wave(sea(1.4, 2));
    const double x = 11, z = -4, t = 2, d = 1e-3;
    const auto e = wave.at(x + d, z, t), w = wave.at(x - d, z, t);
    const auto up = wave.at(x, z + d, t), down = wave.at(x, z - d, t);
    CF_CHECK_CLOSE((e.u - w.u + up.w - down.w) / (2 * d), 0.0, 1e-8);  // no divergence
    CF_CHECK_CLOSE((e.w - w.w - up.u + down.u) / (2 * d), 0.0, 1e-8);  // no rotation
    CF_CHECK_CLOSE(wave.at(x, -13.6, t).w, 0.0, 1e-12);                // flat bed
}

void testRampAndSum() {
    auto p = sea(1.4, 2);
    p.ramp = 7;
    const StokesWave ramped(p), full(sea(1.4, 2));
    CF_CHECK_CLOSE(ramped.elevation(0, 0), 0.0, 1e-15);
    CF_CHECK_CLOSE(ramped.elevation(3, 8), full.elevation(3, 8), 1e-15);

    const auto a = sea(1.0, 1), b = sea(0.5, 1);
    const IrregularSea sum({a, b});
    const StokesWave both(sea(1.5, 1));
    CF_CHECK_CLOSE(sum.elevation(5, 2), both.elevation(5, 2), 1e-12);
    CF_CHECK_CLOSE(sum.at(5, -3, 2).u, both.at(5, -3, 2).u, 1e-12);
    CF_CHECK_CLOSE(sum.at(5, -3, 2).pressure, both.at(5, -3, 2).pressure, 1e-12);
}

template <class Make>
bool throwsInvalid(Make make) {
    try {
        make();
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

void testBadInput() {
    CF_CHECK(throwsInvalid([] { StokesWave w(sea(1.4, 3)); }));
    CF_CHECK(throwsInvalid([] {
        auto p = sea(1.4, 2);
        p.depth = 0;
        StokesWave w(p);
    }));
    CF_CHECK(throwsInvalid([] { IrregularSea s({}); }));
}

}  // namespace

int main() {
    testDispersion();
    testSurfaceConditions();
    testInterior();
    testRampAndSum();
    testBadInput();
    if (cftest::failures == 0) std::printf("waves: all checks passed\n");
    return cftest::failures;
}
