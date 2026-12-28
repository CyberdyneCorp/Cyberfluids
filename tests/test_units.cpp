/// Units: exact round trips, and the scales the wave tank is designed for
/// (dx = 0.2 m, dt = 1 ms, 13.6 m of water).

#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "cyberfluids/core/units.hpp"
#include "testing.hpp"

using cyberfluids::Units;

int main() {
    const Units u{.dx = 0.2, .dt = 1.0e-3, .rho = 1025.0};

    // ---- Round trips. -----------------------------------------------------
    using Convert = double (Units::*)(double) const;
    const Convert pairs[][2] = {
        {&Units::toLength, &Units::fromLength},
        {&Units::toTime, &Units::fromTime},
        {&Units::toVelocity, &Units::fromVelocity},
        {&Units::toAcceleration, &Units::fromAcceleration},
        {&Units::toViscosity, &Units::fromViscosity},
        {&Units::toPressure, &Units::fromPressure},
        {&Units::toForce, &Units::fromForce},
        {&Units::toTorque, &Units::fromTorque},
    };
    for (const auto& [to, from] : pairs)
        for (const double v : {1.0e-6, 0.37, 9.81, 3.6e5})
            CF_CHECK_CLOSE((u.*from)((u.*to)(v)) / v, 1.0, 1e-12);

    // ---- Known values. ----------------------------------------------------
    CF_CHECK_CLOSE(u.toLength(13.6), 68.0, 1e-9);
    CF_CHECK_CLOSE(u.toAcceleration(9.81), 4.905e-5, 1e-12);
    CF_CHECK_CLOSE(u.soundSpeed(), 115.470, 1e-3);
    CF_CHECK_CLOSE(u.mach(1.5), 0.01299, 1e-5);
    CF_CHECK_CLOSE(u.tau(1.0e-6) - 0.5, 7.5e-8, 1e-15);
    // Independent route: force = mass * acceleration, torque = force * length.
    const double cellMass = 1025.0 * 0.2 * 0.2 * 0.2;
    CF_CHECK_CLOSE(u.fromForce(1.0) / (cellMass * u.fromAcceleration(1.0)), 1.0, 1e-12);
    CF_CHECK_CLOSE(u.fromTorque(1.0) / (u.fromForce(1.0) * 0.2), 1.0, 1e-12);
    CF_CHECK_CLOSE(u.fromPressure(1.0) * 0.2 * 0.2 / u.fromForce(1.0), 1.0, 1e-12);

    // ---- Compressibility: 1% at 1 ms passes, 4% at 2 ms warns. ------------
    CF_CHECK_CLOSE(u.hydrostaticDensityRise(13.6), 0.0100, 1e-4);
    CF_CHECK(!u.compressibilityWarning(13.6));
    const Units coarseStep{.dx = 0.2, .dt = 2.0e-3, .rho = 1025.0};
    CF_CHECK_CLOSE(coarseStep.hydrostaticDensityRise(13.6), 0.0400, 1e-3);
    CF_CHECK(coarseStep.compressibilityWarning(13.6).has_value());

    // ---- Validation. ------------------------------------------------------
    u.validate();
    for (const Units bad : {Units{.dx = 0.0}, Units{.dt = -1.0}, Units{.rho = std::nan("")}}) {
        bool rejected = false;
        try {
            bad.validate();
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        CF_CHECK(rejected);
    }

    if (cftest::failures == 0) std::printf("units: all checks passed\n");
    return cftest::failures;
}
