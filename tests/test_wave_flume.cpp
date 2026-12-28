/// Waves in a flume without a body, at the scales of issue #12: 1.4 m high, 7 s period,
/// 13.6 m of water.
///   - zones driving the wave at both ends keep its height and length;
///   - a zone pulling towards still water absorbs it.
/// The default uses 0.8 m cells; `test_wave_flume full` uses 0.4 m and takes minutes.

#include <algorithm>
#include <array>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "cyberfluids/boundary/relaxation_zone.hpp"
#include "cyberfluids/core/descriptors.hpp"
#include "cyberfluids/core/units.hpp"
#include "cyberfluids/dynamics/smagorinsky.hpp"
#include "cyberfluids/physics/waves.hpp"
#include "cyberfluids/timestep/free_surface.hpp"
#include "testing.hpp"

using namespace cyberfluids;
using boundary::RelaxationZones;
using boundary::Side;
using D = descriptors::D3Q19;
using Water = SmagorinskyMRTdynamics3D<double, D>;
using Flow = FreeSurfaceFlow<Water, D>;
using Complex = std::complex<double>;

namespace {

/// The wave found in the tank, as fractions of the intended one.
struct Measured {
    double height, length, reflection;
};

class Flume {
public:
    Flume(double cell, double step, double zone, double middle)
        : units_{.dx = cell, .dt = step, .rho = 1000},
          zone_(units_.toLength(zone)),
          middle_(units_.toLength(middle)),
          level_(units_.toLength(13.6)),
          gravity_(units_.toAcceleration(9.81)),
          domain_{{std::int64_t(2 * zone_ + middle_), 1, std::int64_t(level_ + 7)},
                  {Side::FreeSlip, Side::Periodic, Side::FreeSlip},
                  {Side::FreeSlip, Side::Periodic, Side::FreeSlip}},
          flow_(domain_, Water(1 / (3 * 1e-4 + 0.5), {0, 0, -gravity_})) {}

    physics::StokesWave wave(double ramp) const {
        return physics::StokesWave({.height = units_.toLength(1.4),
                                    .period = units_.toTime(7),
                                    .depth = level_,
                                    .gravity = gravity_,
                                    .ramp = units_.toTime(ramp)});
    }

    template <class Wave>
    void start(const Wave& w) {
        const auto at = [&](auto x, auto z) { return w.at(x + 0.5, z + 0.5 - level_, 0); };
        flow_.initialize(
            [&](auto x, auto, auto z) { return level_ + w.elevation(x + 0.5, 0) - z; },
            [&](auto x, auto, auto z) { return 1 + 3 * std::max(0.0, at(x, z).pressure); },
            [&](auto x, auto, auto z) {
                return std::array<double, 3>{at(x, z).u, 0, at(x, z).w};
            });
    }

    /// Drive `left` and `right` at the two ends and measure over the last period.
    template <class Right>
    Measured run(const physics::StokesWave& left, const Right& right, int periods, double rate) {
        const double pull = rate * units_.dt;
        const RelaxationZones leftZone(domain_, {{0, false, zone_}}, pull);
        const RelaxationZones rightZone(domain_, {{0, true, zone_}}, pull);
        const int period = int(units_.toTime(7) + 0.5);
        std::vector<Complex> amplitude(gauges);
        for (int s = 1; s <= periods * period; ++s) {
            flow_.step();
            leftZone.apply(flow_, left, level_, s);
            rightZone.apply(flow_, right, level_, s);
            if (s <= (periods - 1) * period) continue;
            const Complex turn = std::polar(2.0 / period, left.angularFrequency() * s);
            for (int i = 0; i < gauges; ++i)
                amplitude[i] += (flow_.columnHeight(gauge(i), 0) - level_) * turn;
        }
        return separate(amplitude, left);
    }

private:
    static constexpr int gauges = 9;
    std::int64_t gauge(int i) const {
        return std::int64_t(zone_ + middle_ * (i + 1) / (gauges + 1));
    }

    /// Fit an incoming and a reflected wave to the gauges, trying wavenumbers near theory.
    Measured separate(const std::vector<Complex>& amplitude,
                      const physics::StokesWave& theory) const {
        double bestError = 1e300;
        Measured best{};
        for (double stretch = 0.95; stretch < 1.05; stretch += 2e-4) {
            Complex cross = 0, in = 0, out = 0;
            std::vector<Complex> carrier;
            for (int i = 0; i < gauges; ++i) {
                const double x = double(gauge(i)) + 0.5;
                carrier.push_back(std::polar(1.0, theory.wavenumber() / stretch * x));
                cross += std::conj(carrier[i] * carrier[i]);
                in += std::conj(carrier[i]) * amplitude[i];
                out += carrier[i] * amplitude[i];
            }
            const double determinant = gauges * gauges - std::norm(cross);
            const Complex incoming = (double(gauges) * in - cross * out) / determinant;
            const Complex reflected = (double(gauges) * out - std::conj(cross) * in) / determinant;
            double error = 0;
            for (int i = 0; i < gauges; ++i)
                error += std::norm(amplitude[i] - incoming * carrier[i] -
                                   reflected * std::conj(carrier[i]));
            if (error >= bestError) continue;
            bestError = error;
            best = {2 * std::abs(incoming) / units_.toLength(1.4), stretch,
                    std::abs(reflected) / std::abs(incoming)};
        }
        return best;
    }

    Units units_;
    double zone_, middle_, level_, gravity_;
    boundary::Domain domain_;
    Flow flow_;
};

void report(const char* name, const Measured& m) {
    std::printf("%s: height %+.2f%%, length %+.2f%%, reflection %.1f%%\n", name,
                100 * (m.height - 1), 100 * (m.length - 1), 100 * m.reflection);
}

void testDrivenWave(double cell, double step) {
    Flume flume(cell, step, 22, 44);
    const auto wave = flume.wave(0);
    flume.start(wave);
    const Measured m = flume.run(wave, wave, 3, 4);
    report("driven at both ends", m);
    CF_CHECK_CLOSE(m.height, 1.0, 0.01);
    CF_CHECK_CLOSE(m.length, 1.0, 0.01);
}

/// The zones are half a wavelength long. A third, as for the driven wave, reflects 10%.
void testAbsorbedWave(double cell, double step) {
    Flume flume(cell, step, 33, 44);
    const physics::StillWater still{9.81 * step * step / cell};
    flume.start(still);
    const Measured m = flume.run(flume.wave(7), still, 6, 2);
    report("absorbed at the far end", m);
    CF_CHECK_CLOSE(m.height, 1.0, 0.01);
    CF_CHECK(m.reflection < 0.05);
}

}  // namespace

int main(int argc, char** argv) {
    const bool full = argc > 1 && std::string(argv[1]) == "full";
    const double cell = full ? 0.4 : 0.8, step = full ? 0.002 : 0.004;
    testDrivenWave(cell, step);
    testAbsorbedWave(cell, step);
    if (cftest::failures == 0) std::printf("wave_flume: all checks passed\n");
    return cftest::failures;
}
