/// Single-phase free surface (volume of fluid):
///   - still water stays still, with hydrostatic pressure, wherever the surface lies in a cell;
///   - a standing wave has the period of linear theory;
///   - a dam break follows the experiment of Martin & Moyce (1952);
///   - violent sloshing keeps the interface closed and conserves mass;
///   - a mirrored setup gives the mirrored result;
///   - half a domain with a symmetry plane gives the result of the whole;
///   - a disturbance of still water dies out at very low viscosity;
///   - the fast links of a cell equal the general ones, at the sides and away from them.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "cyberfluids/core/descriptors.hpp"
#include "cyberfluids/dynamics/smagorinsky.hpp"
#include "cyberfluids/timestep/free_surface.hpp"
#include "testing.hpp"

using namespace cyberfluids;
using boundary::Domain;
using boundary::Side;
using D = descriptors::D3Q19;
using Les = SmagorinskyMRTdynamics3D<double, D>;
using Flow = FreeSurfaceFlow<Les, D>;
using Vec = std::array<double, 3>;

namespace {

constexpr auto slip = Side::FreeSlip;
const auto atRest = [](auto, auto, auto) { return Vec{}; };

Les water(double nu, double gravity) { return Les(1 / (3 * nu + 0.5), {0, 0, -gravity}); }

void testStillWater(double depth) {
    const double g = 5e-5;
    Flow flow({{6, 4, 24}, {Side::NoSlip, slip, Side::NoSlip}, {slip, slip, slip}},
              water(1e-3, g));
    flow.initialize([&](auto, auto, auto z) { return depth - z; },
                    [&](auto, auto, auto z) { return 1 + 3 * g * std::max(0.0, depth - z - 0.5); },
                    atRest);
    const double mass = flow.totalMass();
    double moved = 0;
    for (int s = 0; s < 10000; ++s) {
        flow.step();
        if (s % 50 == 0) moved = std::max(moved, std::fabs(flow.columnHeight(3, 2) - depth));
    }
    CF_CHECK_CLOSE(moved, 0.0, 0.05);
    CF_CHECK_CLOSE(flow.totalMass() / mass, 1.0, 1e-6);
    for (const std::int64_t z : {0, 5, 10}) {
        const double pressure = (flow.density(flow.domain().index(3, 2, z)) - 1) / 3;
        CF_CHECK_CLOSE(pressure / (g * (depth - double(z) - 0.5)), 1.0, 0.005);
    }
}

/// Half a wavelength between symmetry planes, started at rest from its highest position.
void testStandingWave() {
    const int length = 64;
    const double depth = 32.37, height = 1.5, g = 5e-5, k = 2 * M_PI / length;
    const double period = 2 * M_PI / std::sqrt(g * k * std::tanh(k * depth));
    Flow flow({{length / 2, 1, 40}, {slip, slip, slip}, {slip, slip, slip}}, water(1e-4, g));
    const auto eta = [&](double x) { return height * std::cos(k * (x + 0.5)); };
    flow.initialize([&](auto x, auto, auto z) { return depth + eta(double(x)) - double(z); },
                    [&](auto x, auto, auto z) {
                        const double up = std::min(double(z) + 0.5, depth);
                        return 1 + 3 * g * std::max(0.0, depth - double(z) - 0.5 +
                                       eta(double(x)) * std::cosh(k * up) / std::cosh(k * depth));
                    },
                    atRest);
    std::vector<double> crossings;
    double previous = height;
    for (int s = 1; crossings.size() < 3 && s < 2 * period; ++s) {
        flow.step();
        double amplitude = 0;
        for (int x = 0; x < length / 2; ++x)
            amplitude += (flow.columnHeight(x, 0) - depth) * std::cos(k * (x + 0.5));
        if (previous * amplitude < 0) crossings.push_back(s - amplitude / (amplitude - previous));
        previous = amplitude;
    }
    CF_CHECK(crossings.size() == 3);
    if (crossings.size() == 3) CF_CHECK_CLOSE((crossings[2] - crossings[0]) / period, 1.0, 0.01);
}

/// Front position Z = x / a against T = t sqrt(g / a) for a square column of water, from
/// table 1 of Martin & Moyce (Phil. Trans. R. Soc. A 244, 312), mean for a = 2.25 in. The
/// authors could not record the start, so they set T = 0.80 at Z = 1.44 in every run.
void testDamBreak() {
    constexpr double measured[][2] = {{1.67, 0.97}, {1.89, 1.14}, {2.11, 1.29}, {2.33, 1.45},
                                      {2.56, 1.62}, {2.78, 1.76}, {3.00, 1.93}, {3.22, 2.07},
                                      {3.44, 2.24}, {3.67, 2.40}, {3.89, 2.54}, {4.11, 2.71}};
    const int a = 20;
    const double g = 1e-4;
    Flow flow({{5 * a, 1, a + 4}, {slip, slip, slip}, {slip, slip, slip}}, water(1e-4, g));
    flow.initialize([&](auto x, auto, auto z) { return x < a && z < a ? 1.0 : 0.0; },
                    [](auto, auto, auto) { return 1.0; }, atRest);
    std::vector<std::array<double, 2>> simulated;  // T, Z
    double front = 1;
    for (int s = 1; front < 4.4 && s < 3000; ++s) {
        flow.step();
        for (int x = 0; x < 5 * a; ++x)
            if (isWet(flow.surface().flags(x, 0, 0))) front = (x + flow.surface().fill(x, 0, 0)) / a;
        simulated.push_back({s * std::sqrt(g / a), front});
    }
    const auto reach = std::find_if(simulated.begin(), simulated.end(),
                                    [](const auto& p) { return p[1] >= 1.44; });
    CF_CHECK(reach != simulated.end());
    if (reach == simulated.end()) return;
    const double shift = 0.80 - (*reach)[0];
    double worst = 0;
    for (const auto& [z, t] : measured) {
        const auto now = std::find_if(simulated.begin(), simulated.end(),
                                      [&](const auto& p) { return p[0] + shift >= t; });
        worst = std::max(worst, now == simulated.end() ? 1.0 : std::fabs((*now)[1] / z - 1));
    }
    std::printf("dam break: front within %.1f%% of the experiment\n", 100 * worst);
    CF_CHECK(worst < 0.10);
}

/// Liquid and gas must never touch, or liquid would leak away.
bool interfaceIsClosed(const Flow& flow) {
    const auto& domain = flow.domain();
    const auto& flags = flow.surface().flags;
    for (std::int64_t c = 0; c < domain.ncells(); ++c) {
        if (flags[c] != CellFlag::Fluid) continue;
        for (int i = 1; i < D::q; ++i) {
            const auto link = boundary::pullSource<D>(domain, domain.position(c), i);
            if (link.cell >= 0 && flags[link.cell] == CellFlag::Gas) return false;
        }
    }
    return true;
}

/// A column collapses in the corner of a closed box and hits the far walls. `mirrored` puts
/// it in the opposite corner.
Flow splash(bool mirrored, int steps) {
    const int n = 24;
    Flow flow({{n, n, 20}, {Side::NoSlip, slip, Side::NoSlip}, {Side::NoSlip, slip, slip}},
              water(1e-3, 2e-4));
    flow.initialize(
        [&](auto x, auto y, auto z) {
            const auto fromWall = mirrored ? n - 1 - x : x;
            return fromWall < 8 && y < 10 && z < 14 ? 1.0 : 0.0;
        },
        [](auto, auto, auto) { return 1.0; }, atRest);
    const double mass = flow.totalMass();
    bool closed = interfaceIsClosed(flow);
    for (int s = 0; s < steps; ++s) {
        flow.step();
        if (s % 50 == 0) closed = closed && interfaceIsClosed(flow);
    }
    CF_CHECK(closed);
    CF_CHECK_CLOSE(flow.totalMass() / mass, 1.0, 1e-10);
    for (std::int64_t c = 0; c < flow.domain().ncells(); ++c) {
        const Vec u = flow.velocity(c);
        if (std::hypot(u[0], u[1], u[2]) < 0.3) continue;  // also catches NaN
        CF_CHECK(!"velocity is out of range");
        break;
    }
    return flow;
}

void testSplash() {
    const Flow left = splash(false, 1500), right = splash(true, 1500);
    double worst = 0;
    const auto& n = left.domain().extent;
    for (std::int64_t x = 0; x < n[0]; ++x)
        for (std::int64_t y = 0; y < n[1]; ++y)
            worst = std::max(worst, std::fabs(left.columnHeight(x, y) -
                                              right.columnHeight(n[0] - 1 - x, y)));
    CF_CHECK_CLOSE(worst, 0.0, 1e-3);
}

/// A column collapses in the middle of a box, and spreads across the plane y = 12.
Flow symmetricCollapse(bool half) {
    const int middle = half ? 0 : 12;
    Flow flow({{24, middle + 12, 18}, {slip, slip, slip}, {slip, slip, slip}},
              water(1e-3, 2e-4));
    flow.initialize(
        [&](auto x, auto y, auto z) {
            const bool inside = y >= middle - 5 && y < middle + 5;
            return x < 9 && inside && z < 12 ? 1.0 : 0.3 * (z == 0);
        },
        [](auto, auto, auto) { return 1.0; }, atRest);
    for (int s = 0; s < 300; ++s) flow.step();
    return flow;
}

void testSymmetryPlane() {
    const Flow half = symmetricCollapse(true), whole = symmetricCollapse(false);
    double worst = 0;
    for (std::int64_t x = 0; x < 24; ++x)
        for (std::int64_t y = 0; y < 12; ++y)
            worst = std::max(worst, std::fabs(half.columnHeight(x, y) -
                                              whole.columnHeight(x, y + 12)));
    std::printf("symmetry plane: surface within %.1e cells\n", worst);
    CF_CHECK_CLOSE(worst, 0.0, 1e-6);
}

void testLowViscosity() {
    constexpr auto periodic = boundary::Side::Periodic;
    Flow flow({{12, 12, 14}, {periodic, periodic, slip}, {periodic, periodic, slip}},
              water(1e-4, 4e-5));
    const auto level = [](auto x, auto y) { return 8.5 + 1e-6 * std::sin(1.7 * x + 2.3 * y * y); };
    flow.initialize([&](auto x, auto y, auto z) { return level(x, y) - z; },
                    [&](auto x, auto y, auto z) {
                        return 1 + 3 * 4e-5 * std::max(0.0, level(x, y) - z - 0.5);
                    },
                    atRest);
    for (int s = 0; s < 3000; ++s) flow.step();
    double worst = 0;
    for (std::int64_t x = 0; x < 12; ++x)
        for (std::int64_t y = 0; y < 12; ++y)
            worst = std::max(worst, std::fabs(flow.columnHeight(x, y) - 8.5));
    std::printf("still water at nu = 1e-4: surface within %.1e cells\n", worst);
    CF_CHECK(worst < 3e-6);
}

void testCellLinks() {
    constexpr auto periodic = boundary::Side::Periodic, wall = boundary::Side::NoSlip;
    const boundary::Domain domain{{5, 4, 6}, {periodic, slip, wall}, {periodic, wall, slip}};
    for (std::int64_t c = 0; c < domain.ncells(); ++c) {
        const boundary::CellLinks<D> links(domain, c);
        for (int i = 0; i < D::q; ++i) {
            const auto fast = links.source(i);
            const auto general = boundary::pullSource<D>(domain, domain.position(c), i);
            CF_CHECK(fast.cell == general.cell && fast.direction == general.direction);
        }
    }
}

}  // namespace

int main() {
    for (const double depth : {16.0, 16.3, 16.95}) testStillWater(depth);
    testStandingWave();
    testDamBreak();
    testSplash();
    testSymmetryPlane();
    testLowViscosity();
    testCellLinks();
    if (cftest::failures == 0) std::printf("free_surface: all checks passed\n");
    return cftest::failures;
}
