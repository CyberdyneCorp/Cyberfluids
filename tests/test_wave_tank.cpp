/// The wave tank as a whole, with a small buoy: 2.5 m wide, in 5 m of water and waves
/// 0.6 m high.
///   - half a tank with a symmetry plane gives the result of the full tank;
///   - the body floats at its draft and follows the outside force;
///   - no water is lost over 9 wave periods with a moving body;
///   - a run continued from a checkpoint is identical;
///   - VTK files cover the requested region;
///   - wrong use is reported.

#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

#include "cyberfluids/solver/wave_tank3d.hpp"
#include "testing.hpp"

using namespace cyberfluids;
using physics::Dof;
using Tank = solver::WaveTank3D<>;

namespace {

const Units units{.dx = 0.25, .dt = 0.002, .rho = 1000};
constexpr double depth = 5, radius = 1.25, halfLength = 1.25, draft = 1.3;
const double mass = 1000 * M_PI * radius * radius * draft;
const double restingHeight = depth - draft + halfLength;

geometry::VoxelField buoy() {
    const int half = 20, n = 2 * half + 1;
    const double h = 0.1, low = -half * h;
    return geometry::voxelizeImplicit(n, n, n, h, {low, low, low},
                                      geometry::Cylinder{2, {0, 0, 0}, radius, halfLength});
}

Tank makeTank(bool symmetric, double length = 16, double width = 4) {
    return Tank({.size = {length, symmetric ? width : 2 * width, 7},
                 .depth = depth,
                 .symmetryY = symmetric},
                units);
}
Tank::Body floating(Dof free) {
    const double inertia = mass * radius * radius;
    return {.mass = mass,
            .inertia = {inertia, inertia, inertia},
            .position = {0, 0, restingHeight},
            .free = free};
}
void addWaves(Tank& tank) {
    tank.setWaves({.height = 0.6, .period = 3, .developed = true});
    tank.setRelaxationZones({.ends = 4});
}

void testSymmetry() {
    std::vector<physics::RigidState> states;
    std::vector<physics::Wrench> forces;
    for (const bool symmetric : {true, false}) {
        Tank tank = makeTank(symmetric);
        addWaves(tank);
        tank.addBody(buoy(), floating(Dof::X | Dof::Z | Dof::RotationY));
        tank.runFor(1.5);
        states.push_back(tank.bodyState());
        forces.push_back(tank.waterForce());
    }
    CF_CHECK_CLOSE(states[0].position[0], states[1].position[0], 1e-6);
    CF_CHECK_CLOSE(states[0].position[2], states[1].position[2], 1e-6);
    CF_CHECK_CLOSE(states[0].angularVelocity[1], states[1].angularVelocity[1], 1e-6);
    CF_CHECK_CLOSE(forces[0].force[2] / forces[1].force[2], 1.0, 1e-6);
    CF_CHECK_CLOSE(forces[1].force[1] / forces[1].force[2], 0.0, 1e-6);
    CF_CHECK(std::fabs(states[0].position[0]) > 0.01);  // it did move
}

void testStillWater() {
    Tank tank = makeTank(true, 8);
    tank.addBody(buoy(), floating(Dof::None));
    double sum = 0;
    for (const auto& r : tank.runFor(2, 0.01)) sum += r.waterForce.force[2] / 200;
    std::printf("buoyancy %+.1f%% from Archimedes' law\n", 100 * (sum / (mass * 9.81) - 1));
    CF_CHECK_CLOSE(sum / (mass * 9.81), 1.0, 0.03);
    CF_CHECK_CLOSE(tank.surfaceHeight().front(), depth, 0.02);
    CF_CHECK_CLOSE(tank.time(), 2.0, 1e-9);
}

/// A steady pull equal to the weight, for a body free only along x: a = F / (m + added).
void testExternalForce() {
    Tank tank = makeTank(true, 8);
    tank.addBody(buoy(), floating(Dof::X));
    double lastTime = -1;
    tank.setExternalForce([&](double t, const physics::RigidState& s) {
        lastTime = t;
        CF_CHECK_CLOSE(s.position[2], restingHeight, 1e-9);
        return physics::Wrench{.force = {mass * 0.5, 0, 0}};
    });
    tank.runFor(0.4);
    CF_CHECK_CLOSE(lastTime, 0.4 - units.dt, 1e-9);
    const double speed = tank.bodyState().velocity[0];
    CF_CHECK(speed > 0.3 * 0.5 * 0.4 && speed < 0.5 * 0.4);
}

void testWaterBalance() {
    Tank tank = makeTank(true, 10, 3);
    // No relaxation zones, because they add and remove water on purpose.
    tank.setWaves({.height = 0.6, .period = 3, .developed = true});
    tank.addBody(buoy(), floating(Dof::X | Dof::Z));
    tank.setExternalForce([](double, const physics::RigidState& s) {  // a soft mooring
        return physics::Wrench{.force = {-0.5 * mass * s.position[0], 0, 0}};
    });
    const double before = tank.waterMass();
    tank.runFor(27);
    std::printf("water after 9 periods: %+.1e, body at %+.2f, %+.2f m\n",
                tank.waterMass() / before - 1, tank.bodyState().position[0],
                tank.bodyState().position[2] - restingHeight);
    CF_CHECK_CLOSE(tank.waterMass() / before, 1.0, 1e-9);
    const double height = tank.surfaceHeight().front();
    CF_CHECK(height > depth - 1 && height < depth + 1);
}

void testCheckpoint() {
    const auto make = [] {
        Tank tank = makeTank(true, 10, 3);
        addWaves(tank);
        tank.addBody(buoy(), floating(Dof::X | Dof::Z));
        return tank;
    };
    Tank first = make();
    first.runFor(0.5);
    first.saveCheckpoint("wave_tank_checkpoint.npz");
    first.runFor(0.5);
    Tank second = make();
    second.loadCheckpoint("wave_tank_checkpoint.npz");
    CF_CHECK_CLOSE(second.time(), 0.5, 1e-12);
    second.runFor(0.5);
    CF_CHECK(first.surfaceHeight() == second.surfaceHeight());
    CF_CHECK(first.bodyState().position == second.bodyState().position);
    CF_CHECK(first.waterForce().force == second.waterForce().force);
}

void testVtk() {
    Tank tank = makeTank(true, 8);
    tank.writeVtk("wave_tank.vtk", {.low = {-1, 0, 3}, .high = {1, 1, 6}, .stride = 2});
    std::ifstream file("wave_tank.vtk");
    std::string line, text;
    for (int k = 0; k < 7 && std::getline(file, line); ++k) text += line + "\n";
    // Cells of 0.25 m: centres from -0.875, 0.125 and 3.125 m, every 0.5 m.
    CF_CHECK(text.find("DIMENSIONS 4 2 6") != std::string::npos);
    CF_CHECK(text.find("ORIGIN -0.875 0.125 3.125") != std::string::npos);
    CF_CHECK(text.find("SPACING 0.5 0.5 0.5") != std::string::npos);
}

template <class Error>
bool throws(const std::function<void()>& call) {
    try {
        call();
    } catch (const Error&) {
        return true;
    }
    return false;
}

void testWrongUse() {
    CF_CHECK(throws<std::invalid_argument>([] { Tank({.size = {8, 4, 4}, .depth = 5}, units); }));
    CF_CHECK(throws<std::invalid_argument>([] {
        Tank tank = makeTank(true, 8);
        tank.addBody(buoy(), floating(Dof::Y));
    }));
    CF_CHECK(throws<std::logic_error>([] { makeTank(true, 8).bodyState(); }));
    CF_CHECK(throws<std::logic_error>([] {
        Tank tank = makeTank(true, 8);
        tank.step();
        tank.setWaves({.height = 0.6, .period = 3});
    }));
    // A tank of another size, and one without the body, must refuse the checkpoint.
    CF_CHECK(throws<std::runtime_error>(
        [] { makeTank(true, 8).loadCheckpoint("wave_tank_checkpoint.npz"); }));
    CF_CHECK(throws<std::runtime_error>(
        [] { makeTank(true, 10, 3).loadCheckpoint("wave_tank_checkpoint.npz"); }));
    CF_CHECK(!makeTank(true, 8).warning());
    CF_CHECK(Tank({.size = {8, 4, 7}, .depth = 5}, {.dx = 0.25, .dt = 0.01}).warning());
}

}  // namespace

int main() {
    testSymmetry();
    testStillWater();
    testExternalForce();
    testWaterBalance();
    testCheckpoint();
    testVtk();
    testWrongUse();
    if (cftest::failures == 0) std::printf("wave_tank: all checks passed\n");
    return cftest::failures;
}
