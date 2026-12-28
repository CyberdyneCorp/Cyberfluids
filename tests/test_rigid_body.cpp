/// Motion of a rigid body without water.

#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "cyberfluids/physics/rigid_body.hpp"
#include "testing.hpp"

using namespace cyberfluids::physics;

namespace {

void testFreeFall() {
    const RigidBody body({.mass = 2});
    RigidState s;
    for (int k = 0; k < 1000; ++k) body.advance(s, {.force = {0, 0, -20}}, 1e-3);
    CF_CHECK_CLOSE(s.velocity[2], -10.0, 1e-10);
    CF_CHECK_CLOSE(s.position[2], -5.0, 0.01);
}

/// A half turn about z carries a point of the body from +x to -x.
void testTurn() {
    const RigidBody body({});
    RigidState s;
    s.angularVelocity = {0, 0, M_PI};
    for (int k = 0; k < 100; ++k) body.advance(s, {}, 0.01);
    const Vec3 p = s.toWorld({1, 0, 0}), back = s.toBody(p);
    CF_CHECK_CLOSE(p[0], -1.0, 1e-12);
    CF_CHECK_CLOSE(p[1], 0.0, 1e-12);
    CF_CHECK_CLOSE(back[0], 1.0, 1e-12);
    CF_CHECK_CLOSE(s.velocityAt({2, 0, 0})[1], 2 * M_PI, 1e-12);
}

/// Without torque, an uneven body tumbles but keeps its angular momentum and energy.
void testTumbling() {
    const Vec3 inertia{1, 2, 3};
    const RigidBody body({.mass = 1, .inertia = inertia});
    RigidState s;
    s.angularVelocity = {0.3, 1.0, 0.2};
    const auto momentum = [&] {
        Vec3 l = s.toBody(s.angularVelocity);
        for (int a = 0; a < 3; ++a) l[a] *= inertia[a];
        return s.toWorld(l);
    };
    const Vec3 before = momentum();
    for (int k = 0; k < 100000; ++k) body.advance(s, {}, 1e-4);
    const Vec3 after = momentum();
    for (int a = 0; a < 3; ++a) CF_CHECK_CLOSE(after[a], before[a], 1e-3);
}

/// A torque about y on a tilted body that may only turn about y.
void testLockedMotions() {
    const RigidBody body({.mass = 1, .inertia = {1, 2, 3}, .free = Dof::X | Dof::RotationY});
    RigidState s;
    s.velocity = {0, 0.5, 0};
    s.orientation = {std::cos(0.2), std::sin(0.2), 0, 0};
    body.advance(s, {.force = {1, 1, 1}, .torque = {1, 1, 1}});
    CF_CHECK_CLOSE(s.velocity[0], 1.0, 1e-15);
    CF_CHECK_CLOSE(s.velocity[1], 0.5, 1e-15);  // towed at the speed it was given
    CF_CHECK_CLOSE(s.velocity[2], 0.0, 1e-15);
    CF_CHECK_CLOSE(s.angularVelocity[0], 0.0, 1e-15);
    const double c = std::cos(0.4), q = std::sin(0.4);
    CF_CHECK_CLOSE(s.angularVelocity[1], 1 / (2 * c * c + 3 * q * q), 1e-12);
    CF_CHECK_CLOSE(s.angularVelocity[2], 0.0, 1e-15);
}

void testBadInput() {
    bool thrown = false;
    try {
        RigidBody body({.mass = 0});
    } catch (const std::invalid_argument&) {
        thrown = true;
    }
    CF_CHECK(thrown);
}

}  // namespace

int main() {
    testFreeFall();
    testTurn();
    testTumbling();
    testLockedMotions();
    testBadInput();
    if (cftest::failures == 0) std::printf("rigid_body: all checks passed\n");
    return cftest::failures;
}
