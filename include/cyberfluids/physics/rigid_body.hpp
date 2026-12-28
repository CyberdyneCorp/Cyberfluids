#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <utility>

#include "cyberfluids/physics/wrench.hpp"

namespace cyberfluids::physics {

using Vec3 = std::array<double, 3>;

inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

/// Motions a body is free to make: along and about the x, y and z axes of the tank.
/// Combine them with `|`.
enum class Dof : std::uint8_t {
    None = 0,
    X = 1,
    Y = 2,
    Z = 4,
    RotationX = 8,
    RotationY = 16,
    RotationZ = 32,
    All = 63,
};
constexpr Dof operator|(Dof a, Dof b) {
    return static_cast<Dof>(static_cast<std::uint8_t>(a) | static_cast<std::uint8_t>(b));
}
constexpr bool allows(Dof set, Dof one) {
    return (static_cast<std::uint8_t>(set) & static_cast<std::uint8_t>(one)) != 0;
}

/// Where a rigid body is and how it moves.
struct RigidState {
    Vec3 position{};                                 ///< of the centre of mass
    std::array<double, 4> orientation{1, 0, 0, 0};  ///< unit quaternion (w, x, y, z)
    Vec3 velocity{};
    Vec3 angularVelocity{};  ///< in tank axes

    /// Turn a vector from body axes to tank axes.
    Vec3 toWorld(const Vec3& v) const { return rotate(v, 1); }
    /// Turn a vector from tank axes to body axes.
    Vec3 toBody(const Vec3& v) const { return rotate(v, -1); }
    /// Velocity of the material point of the body at `point`.
    Vec3 velocityAt(const Vec3& point) const {
        const Vec3 spin = cross(angularVelocity, {point[0] - position[0], point[1] - position[1],
                                                  point[2] - position[2]});
        return {velocity[0] + spin[0], velocity[1] + spin[1], velocity[2] + spin[2]};
    }

private:
    Vec3 rotate(const Vec3& v, double sense) const {
        const Vec3 axis{sense * orientation[1], sense * orientation[2], sense * orientation[3]};
        const Vec3 t = cross(axis, v), tt = cross(axis, t);
        Vec3 out{};
        for (int a = 0; a < 3; ++a) out[a] = v[a] + 2 * (orientation[0] * t[a] + tt[a]);
        return out;
    }
};

/// Mass properties of a rigid body, and its motion under a force and torque.
class RigidBody {
public:
    struct Parameters {
        double mass = 1;
        Vec3 inertia{1, 1, 1};  ///< principal moments, about the body's own axes
        Dof free = Dof::All;
    };
    explicit RigidBody(const Parameters& p) : p_(p) {
        if (!(p.mass > 0 && p.inertia[0] > 0 && p.inertia[1] > 0 && p.inertia[2] > 0))
            throw std::invalid_argument("RigidBody: mass and moments of inertia must be positive");
    }

    double mass() const { return p_.mass; }
    Dof free() const { return p_.free; }

    /// Move `state` forward by `dt`. The torque is about the centre of mass. Motions that
    /// are not free keep their velocity, which allows a body to be towed.
    void advance(RigidState& state, const Wrench& wrench, double dt = 1) const {
        constexpr std::array along{Dof::X, Dof::Y, Dof::Z};
        for (int a = 0; a < 3; ++a) {
            if (allows(p_.free, along[a])) state.velocity[a] += dt * wrench.force[a] / p_.mass;
            state.position[a] += dt * state.velocity[a];
        }
        const Vec3 spinUp = angularAcceleration(state, wrench.torque);
        for (int a = 0; a < 3; ++a) state.angularVelocity[a] += dt * spinUp[a];
        turn(state, dt);
    }

private:
    using Matrix = std::array<Vec3, 3>;

    Matrix worldInertia(const RigidState& state) const {
        Matrix m{};
        for (int k = 0; k < 3; ++k) {
            Vec3 unit{};
            unit[k] = 1;
            const Vec3 axis = state.toWorld(unit);
            for (int a = 0; a < 3; ++a)
                for (int b = 0; b < 3; ++b) m[a][b] += p_.inertia[k] * axis[a] * axis[b];
        }
        return m;
    }

    /// Solves I w' = torque - w x (I w) for the rotations that are free.
    Vec3 angularAcceleration(const RigidState& state, const Vec3& torque) const {
        constexpr std::array about{Dof::RotationX, Dof::RotationY, Dof::RotationZ};
        Matrix m = worldInertia(state);
        const Vec3& w = state.angularVelocity;
        Vec3 momentum{};
        for (int a = 0; a < 3; ++a)
            for (int b = 0; b < 3; ++b) momentum[a] += m[a][b] * w[b];
        const Vec3 gyro = cross(w, momentum);
        Vec3 rhs{};
        for (int a = 0; a < 3; ++a) {
            if (allows(p_.free, about[a])) {
                rhs[a] = torque[a] - gyro[a];
                continue;
            }
            for (int b = 0; b < 3; ++b) m[a][b] = m[b][a] = a == b ? 1 : 0;
        }
        return solve(m, rhs);
    }

    /// Solution of a symmetric 3 x 3 system by Cramer's rule.
    static Vec3 solve(const Matrix& m, const Vec3& rhs) {
        const Vec3 c0 = cross(m[1], m[2]), c1 = cross(m[2], m[0]), c2 = cross(m[0], m[1]);
        const double det = m[0][0] * c0[0] + m[0][1] * c0[1] + m[0][2] * c0[2];
        Vec3 x{};
        for (int a = 0; a < 3; ++a) x[a] = (c0[a] * rhs[0] + c1[a] * rhs[1] + c2[a] * rhs[2]) / det;
        return x;
    }

    static void turn(RigidState& state, double dt) {
        const Vec3& w = state.angularVelocity;
        const double rate = std::hypot(w[0], w[1], w[2]);
        if (rate == 0) return;
        const double half = 0.5 * rate * dt, s = std::sin(half) / rate;
        const Vec3 v{s * w[0], s * w[1], s * w[2]};
        const auto q = state.orientation;
        const Vec3 old{q[1], q[2], q[3]}, twist = cross(v, old);
        const double c = std::cos(half);
        std::array<double, 4> next{c * q[0] - v[0] * old[0] - v[1] * old[1] - v[2] * old[2]};
        for (int a = 0; a < 3; ++a) next[a + 1] = c * old[a] + q[0] * v[a] + twist[a];
        const double norm = std::sqrt(next[0] * next[0] + next[1] * next[1] + next[2] * next[2] +
                                      next[3] * next[3]);
        for (int a = 0; a < 4; ++a) state.orientation[a] = next[a] / norm;
    }

    Parameters p_;
};

}  // namespace cyberfluids::physics
