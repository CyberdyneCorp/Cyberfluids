/// A rigid body moving through water:
///   - its shape is sampled correctly at any position and angle;
///   - a sphere towed through still water has the drag of a fixed one in a stream;
///   - a settling sphere reaches the speed measured by ten Cate et al. (2002);
///   - a floating cylinder has the draft of Archimedes' law;
///   - a body pushed up and down through the surface leaves the amount of water unchanged.
///
/// `test_moving_body full` runs the settling sphere at 12 cells per diameter for all three
/// Reynolds numbers, which takes minutes.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "cyberfluids/boundary/moving_body.hpp"
#include "cyberfluids/core/descriptors.hpp"
#include "cyberfluids/dynamics/smagorinsky.hpp"
#include "cyberfluids/timestep/free_surface.hpp"
#include "testing.hpp"

using namespace cyberfluids;
using boundary::Domain;
using boundary::MovingBody;
using boundary::Side;
using physics::Dof;
using physics::RigidBody;
using physics::RigidState;
using D = descriptors::D3Q19;
using Water = SmagorinskyMRTdynamics3D<double, D>;
using Flow = FreeSurfaceFlow<Water, D>;
using Vec = std::array<double, 3>;

namespace {

constexpr auto slip = Side::FreeSlip, wall = Side::NoSlip, wrap = Side::Periodic;
const auto one = [](auto, auto, auto) { return 1.0; };
const auto atRest = [](auto, auto, auto) { return Vec{}; };

double omega(double viscosity) { return 1 / (3 * viscosity + 0.5); }

/// Sample a shape every half cell, in a cube around the centre of mass.
template <class Shape>
geometry::VoxelField sample(const Shape& shape, double radius) {
    const int half = int(std::ceil(radius)) + 3, n = 4 * half + 1;
    const double low = -half;
    return geometry::voxelizeImplicit(n, n, n, 0.5, {low, low, low}, shape);
}
geometry::VoxelField sphere(double radius) {
    return sample(geometry::Sphere{{0, 0, 0}, radius}, radius);
}

void testShape() {
    RigidState state;
    state.position = {10.3, 9.8, 11.1};
    state.orientation = {std::cos(M_PI / 4), 0, std::sin(M_PI / 4), 0};  // 90 degrees about y
    const geometry::Cylinder upright{2, {0, 0, 0}, 3, 6};
    const MovingBody body(sample(upright, 6), RigidBody({}), state);
    // The cylinder now lies along x.
    CF_CHECK_CLOSE(body.distance({14.3, 9.8, 11.1}), -2.0, 0.05);
    CF_CHECK_CLOSE(body.distance({18.3, 9.8, 11.1}), 2.0, 0.05);
    CF_CHECK_CLOSE(body.distance({10.3, 9.8, 16.1}), 2.0, 0.05);
    CF_CHECK(body.distance({60, 9.8, 11.1}) > 30);
}

/// Mean drag from step 150 to 400 after a sudden start.
double sphereDrag(bool towed) {
    const double speed = 0.04, radius = 4;
    Flow flow({{60, 28, 28}, {wrap, slip, slip}, {wrap, slip, slip}},
              Water(omega(0.016), {}, 0.0));
    RigidState state;
    state.position = {towed ? 45.3 : 30.3, 13.5, 13.5};
    if (towed) state.velocity = {-speed, 0, 0};
    MovingBody body(sphere(radius), RigidBody({.free = Dof::None}), state);
    body.place(flow);
    flow.initialize(one, one, [&](auto, auto, auto) { return Vec{towed ? 0 : speed, 0, 0}; });
    double sum = 0;
    for (int s = 1; s <= 400; ++s) {
        body.step(flow);
        if (s > 150) sum += body.waterForce().force[0];
    }
    return sum / 250;
}

void testTowedSphere() {
    const double fixed = sphereDrag(false), towed = sphereDrag(true);
    std::printf("towed sphere: drag %+.1f%% from the fixed one\n", 100 * (towed / fixed - 1));
    CF_CHECK_CLOSE(towed / fixed, 1.0, 0.02);
}

/// A 15 mm sphere of 1120 kg/m^3 falling 120 mm in a tank of 100 x 100 x 160 mm.
struct Settling {
    double fluidDensity, viscosity;  ///< kg/m^3, Pa s
    double terminalSpeed;            ///< m/s, in an unbounded fluid
    double measuredPeak;             ///< as a fraction of terminalSpeed
};

/// Simulates a quarter of the tank, so the body has a quarter of its mass.
void testSettlingSphere(const Settling& exp, double cellsPerDiameter, double latticeSpeed) {
    const double dx = 0.015 / cellsPerDiameter, dt = latticeSpeed * dx / exp.terminalSpeed;
    const double nu = exp.viscosity / exp.fluidDensity * dt / (dx * dx);
    const std::int64_t half = std::lround(0.05 / dx), height = std::lround(0.16 / dx);
    Flow flow({{half, half, height}, {slip, slip, wall}, {wall, wall, wall}},
              Water(omega(nu), {}, 0.0));

    const double radius = cellsPerDiameter / 2, volume = M_PI * radius * radius * radius / 3;
    const double ratio = 1120 / exp.fluidDensity, gravity = 9.81 * dt * dt / dx;
    RigidState state;
    state.position = {-0.5, -0.5, 0.1275 / dx - 0.5};
    MovingBody body(sphere(radius), RigidBody({.mass = ratio * volume, .free = Dof::Z}), state);
    body.place(flow);
    flow.initialize(one, one, atRest);

    // The water has no gravity here, so the body gets its weight less its buoyancy.
    const physics::Wrench weight{.force = {0, 0, -(ratio - 1) * volume * gravity}};
    double peak = 0;
    for (int s = 0; s < 100000 && body.state().position[2] > radius + 1.5; ++s) {
        body.step(flow, weight);
        peak = std::max(peak, -body.state().velocity[2]);
    }
    peak /= latticeSpeed;
    std::printf("settling sphere, Re = %.1f: peak speed %.3f, measured %.3f\n",
                exp.fluidDensity * exp.terminalSpeed * 0.015 / exp.viscosity, peak,
                exp.measuredPeak);
    CF_CHECK_CLOSE(peak / exp.measuredPeak, 1.0, 0.05);
}

/// A quarter of a tank with a floating cylinder in the corner.
struct Floating {
    static constexpr double gravity = 2e-4, level = 18.3, radius = 6.2, halfLength = 7,
                            draft = 8.13;
    static constexpr double area = M_PI * radius * radius / 4;  // a quarter of the waterplane
    static constexpr double restingHeight = level - 0.5 - draft + halfLength;

    Flow flow{{{22, 22, 34}, {slip, slip, slip}, {slip, slip, slip}},
              Water(omega(2e-3), {0, 0, -gravity})};
    MovingBody body;

    Floating(double offset, Dof free)
        : body(sample(geometry::Cylinder{2, {0, 0, 0}, radius, halfLength}, halfLength),
               RigidBody({.mass = area * draft, .free = free}),
               {.position = {-0.5, -0.5, restingHeight + offset}}) {
        body.place(flow);
        flow.initialize([](auto, auto, auto z) { return level - z; },
                        [](auto, auto, auto z) {
                            return 1 + 3 * gravity * std::max(0.0, level - z - 0.5);
                        },
                        atRest);
    }
};

/// Buoyancy must follow the draft smoothly, wherever the flat bottom lies in a cell.
void testBuoyancy() {
    for (const double offset : {-0.3, 0.0, 0.3, 0.6}) {
        Floating tank(offset, Dof::None);
        double sum = 0;
        for (int s = 1; s <= 600; ++s) {
            tank.body.step(tank.flow);
            if (s > 300) sum += tank.body.waterForce().force[2];
        }
        const double draft = Floating::draft - offset;
        const double ratio = sum / 300 / (Floating::area * draft * Floating::gravity);
        std::printf("buoyancy at draft %.2f: %+.1f%% from Archimedes' law\n", draft,
                    100 * (ratio - 1));
        CF_CHECK_CLOSE(ratio, 1.0, 0.02);
    }
}

/// Released at its expected draft, the body bobs a little. Its mean position over a period of
/// about 1,500 steps must be the expected one.
void testDraft() {
    Floating tank(0, Dof::Z);
    const physics::Wrench weight{.force = {0, 0, -tank.body.body().mass() * Floating::gravity}};
    double sum = 0;
    for (int s = 0; s < 2500; ++s) {
        tank.body.step(tank.flow, weight);
        if (s >= 1000) sum += tank.body.state().position[2] - Floating::restingHeight;
    }
    std::printf("floating: %+.3f cells from the expected height\n", sum / 1500);
    CF_CHECK_CLOSE(sum / 1500, 0.0, 0.1);
}

void testMassWithMovingBody() {
    Floating tank(0, Dof::None);
    const double before = tank.flow.totalMass();
    double waiting = 0;
    for (int s = 0; s < 2000; ++s) {
        tank.body.state().velocity = {0, 0, 0.01 * std::sin(2 * M_PI * s / 1000)};
        tank.body.step(tank.flow);
        waiting = std::max(waiting, std::fabs(tank.flow.surface().displaced));
    }
    std::printf("moving body: %.2f%% of the water in transit at most\n", 100 * waiting / before);
    CF_CHECK_CLOSE(tank.flow.totalMass() / before, 1.0, 1e-10);
    CF_CHECK(waiting < 0.01 * before);
}

}  // namespace

int main(int argc, char** argv) {
    const Settling re4{965, 0.212, 0.060, 0.953}, re12{962, 0.113, 0.091, 0.959},
        re32{960, 0.058, 0.128, 0.955};
    if (argc > 1 && std::string(argv[1]) == "full") {
        testSettlingSphere(re4, 12, 0.015);
        testSettlingSphere(re12, 12, 0.02);
        testSettlingSphere(re32, 12, 0.03);
        return cftest::failures;
    }
    testShape();
    testTowedSphere();
    testSettlingSphere(re32, 8, 0.04);
    testBuoyancy();
    testDraft();
    testMassWithMovingBody();
    if (cftest::failures == 0) std::printf("moving_body: all checks passed\n");
    return cftest::failures;
}
