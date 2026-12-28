#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace cyberfluids::physics {

/// State of the water at one point.
struct WaveState {
    double u = 0;         ///< velocity along x
    double w = 0;         ///< velocity upwards
    double pressure = 0;  ///< pressure above the gas, divided by the density of water
};

/// A regular wave travelling towards +x over a flat bed, by Stokes theory of first or
/// second order. Any consistent units work: SI, or cells and steps. `z` is the height above
/// the still water level, so the bed is at `z = -depth`.
class StokesWave {
public:
    struct Parameters {
        double height;       ///< crest to trough
        double period;
        double depth;        ///< of still water
        double gravity;
        int order = 2;       ///< 1 (linear) or 2
        double phase = 0;    ///< in radians; 0 puts a crest at x = 0 when t = 0
        double ramp = 0;     ///< the wave grows from nothing over this time
    };

    explicit StokesWave(const Parameters& p) : p_(p), omega_(2 * std::numbers::pi / p.period) {
        if (!(p.height >= 0 && p.period > 0 && p.depth > 0 && p.gravity > 0))
            throw std::invalid_argument("StokesWave: period, depth and gravity must be positive");
        if (p.order != 1 && p.order != 2)
            throw std::invalid_argument("StokesWave: order must be 1 or 2");
        k_ = solveDispersion();
    }

    double wavenumber() const { return k_; }
    double wavelength() const { return 2 * std::numbers::pi / k_; }
    double angularFrequency() const { return omega_; }
    double phaseSpeed() const { return omega_ / k_; }

    /// Height of the surface above still water.
    double elevation(double x, double t) const {
        const double a = amplitude(t), theta = phaseAt(x, t);
        const double first = a * std::cos(theta);
        if (p_.order == 1) return first;
        const double kh = k_ * p_.depth, s = std::sinh(kh);
        const double second =
            0.25 * k_ * a * a * std::cosh(kh) * (2 + std::cosh(2 * kh)) / (s * s * s);
        return first + second * std::cos(2 * theta);
    }

    /// Velocity and pressure. Above the surface the formulas are simply continued.
    WaveState at(double x, double z, double t) const {
        const double a = amplitude(t), theta = phaseAt(x, t);
        const double kh = k_ * p_.depth, kz = k_ * (z + p_.depth), s = std::sinh(kh);
        const double first = a * omega_ / s;
        WaveState state{first * std::cosh(kz) * std::cos(theta),
                        first * std::sinh(kz) * std::sin(theta), 0};
        if (p_.order == 1) {
            state.pressure = phaseSpeed() * state.u - p_.gravity * z;
            return state;
        }
        const double second = 0.75 * a * a * omega_ * k_ / (s * s * s * s);
        state.u += second * std::cosh(2 * kz) * std::cos(2 * theta);
        state.w += second * std::sinh(2 * kz) * std::sin(2 * theta);
        // Bernoulli. The constant makes the pressure vanish at a surface of zero mean height.
        const double constant = first * first / 4;
        state.pressure = constant + phaseSpeed() * state.u - p_.gravity * z -
                         0.5 * (state.u * state.u + state.w * state.w);
        return state;
    }

private:
    double phaseAt(double x, double t) const { return k_ * x - omega_ * t + p_.phase; }
    double amplitude(double t) const {
        if (t >= p_.ramp) return p_.height / 2;
        const double s = std::max(t, 0.0) / p_.ramp;
        return p_.height / 2 * s * s * (3 - 2 * s);
    }
    /// Newton iteration for omega^2 = g k tanh(k h).
    double solveDispersion() const {
        const double target = omega_ * omega_ * p_.depth / p_.gravity;
        double kh = target / std::sqrt(std::tanh(target));
        for (int i = 0; i < 20; ++i) {
            const double tanh = std::tanh(kh);
            kh -= (kh * tanh - target) / (tanh + kh * (1 - tanh * tanh));
        }
        return kh / p_.depth;
    }

    StokesWave::Parameters p_;
    double omega_;
    double k_ = 0;
};

/// Water at rest: the target of a zone that only absorbs.
struct StillWater {
    double gravity;
    double elevation(double, double) const { return 0; }
    WaveState at(double, double z, double) const { return {0, 0, -gravity * z}; }
};

/// An irregular sea: the sum of linear waves of the same depth and gravity.
class IrregularSea {
public:
    explicit IrregularSea(const std::vector<StokesWave::Parameters>& components) {
        if (components.empty()) throw std::invalid_argument("IrregularSea: no components");
        gravity_ = components.front().gravity;
        for (auto parameters : components) {
            parameters.order = 1;
            waves_.emplace_back(parameters);
        }
    }
    double elevation(double x, double t) const {
        double sum = 0;
        for (const auto& wave : waves_) sum += wave.elevation(x, t);
        return sum;
    }
    WaveState at(double x, double z, double t) const {
        WaveState sum{0, 0, -gravity_ * z};
        for (const auto& wave : waves_) {
            const WaveState one = wave.at(x, z, t);
            sum.u += one.u;
            sum.w += one.w;
            sum.pressure += one.pressure + gravity_ * z;
        }
        return sum;
    }

private:
    std::vector<StokesWave> waves_;
    double gravity_ = 0;
};

}  // namespace cyberfluids::physics
