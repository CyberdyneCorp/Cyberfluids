#pragma once

#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>

namespace cyberfluids {

/// Converts between SI and lattice units for a grid with cell size `dx` [m], time
/// step `dt` [s] and reference density `rho` [kg/m^3]. Lattice density 1
/// corresponds to `rho`. `to*` functions go from SI to lattice units and `from*`
/// functions back. See openspec/specs/core-data-structures/spec.md.
///
/// The sound speed is that of the hydrodynamic lattices (cs2 = 1/3).
struct Units {
    static constexpr double latticeCs2 = 1.0 / 3.0;
    /// Largest hydrostatic density rise `g h / cs^2` accepted without a warning.
    static constexpr double maxDensityRise = 0.02;

    double dx = 1.0;
    double dt = 1.0;
    double rho = 1.0;

    // SI value of one lattice unit of each quantity.
    double velocityScale() const { return dx / dt; }
    double accelerationScale() const { return dx / (dt * dt); }
    double viscosityScale() const { return dx * dx / dt; }  // kinematic
    double pressureScale() const { return rho * velocityScale() * velocityScale(); }
    double forceScale() const { return pressureScale() * dx * dx; }
    double torqueScale() const { return forceScale() * dx; }

    double toLength(double metres) const { return metres / dx; }
    double fromLength(double cells) const { return cells * dx; }
    double toTime(double seconds) const { return seconds / dt; }
    double fromTime(double steps) const { return steps * dt; }
    double toVelocity(double v) const { return v / velocityScale(); }
    double fromVelocity(double v) const { return v * velocityScale(); }
    double toAcceleration(double a) const { return a / accelerationScale(); }
    double fromAcceleration(double a) const { return a * accelerationScale(); }
    double toViscosity(double nu) const { return nu / viscosityScale(); }
    double fromViscosity(double nu) const { return nu * viscosityScale(); }
    double toPressure(double p) const { return p / pressureScale(); }
    double fromPressure(double p) const { return p * pressureScale(); }
    double toForce(double f) const { return f / forceScale(); }
    double fromForce(double f) const { return f * forceScale(); }
    double toTorque(double m) const { return m / torqueScale(); }
    double fromTorque(double m) const { return m * torqueScale(); }

    /// Lattice sound speed in m/s.
    double soundSpeed() const { return std::sqrt(latticeCs2) * velocityScale(); }
    /// Mach number of a flow at `speed` [m/s].
    double mach(double speed) const { return speed / soundSpeed(); }
    /// Relaxation time for a kinematic viscosity `nu` [m^2/s]; omega = 1 / tau.
    double tau(double nu) const { return toViscosity(nu) / latticeCs2 + 0.5; }

    /// Relative density rise `g h / cs^2` at `depth` [m] under `gravity` [m/s^2].
    double hydrostaticDensityRise(double depth, double gravity = 9.81) const {
        return gravity * depth / (soundSpeed() * soundSpeed());
    }
    /// A warning if water of this depth would be noticeably compressed, which
    /// shortens waves. Reducing `dt` helps.
    std::optional<std::string> compressibilityWarning(double depth, double gravity = 9.81) const {
        const double rise = hydrostaticDensityRise(depth, gravity);
        if (rise <= maxDensityRise) return std::nullopt;
        return "Units: density rises by " + std::to_string(100.0 * rise) + "% over a depth of " +
               std::to_string(depth) + " m (limit " + std::to_string(100.0 * maxDensityRise) +
               "%); reduce dt";
    }

    /// Throws std::invalid_argument unless all three scales are positive and finite.
    void validate() const {
        for (const double v : {dx, dt, rho})
            if (!(v > 0.0) || !std::isfinite(v))
                throw std::invalid_argument("Units: dx, dt and rho must be positive and finite");
    }
};

}  // namespace cyberfluids
