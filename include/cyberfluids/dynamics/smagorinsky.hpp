#pragma once

#include <array>
#include <cmath>

#include "cyberfluids/core/cell.hpp"
#include "cyberfluids/core/descriptor.hpp"
#include "cyberfluids/core/dynamics.hpp"
#include "cyberfluids/dynamics/mrt3d.hpp"

namespace cyberfluids {

/// Large-eddy simulation for D3Q19: ForcedMRTdynamics3D with a Smagorinsky eddy
/// viscosity `nu_t = Cs^2 |S|` (lattice units, filter width of one cell) added in
/// each cell. It keeps flows stable when the molecular viscosity is too low for the
/// grid. See openspec/specs/collision-dynamics/spec.md.
///
/// The strain rate follows from the non-equilibrium stress `Pi` of the cell itself
/// (Hou et al. 1996), so no neighbours are read:
///
///   tau = (tau0 + sqrt(tau0^2 + 18 sqrt(2) Cs^2 |Pi| / rho)) / 2,   |Pi| = sqrt(Pi:Pi)
///
/// With `Cs = 0` the result equals ForcedMRTdynamics3D bit for bit.
template <class T, LatticeDescriptor Descriptor>
class SmagorinskyMRTdynamics3D final : public Dynamics<T, Descriptor> {
public:
    using Base = Dynamics<T, Descriptor>;
    using Velocity = typename Base::Velocity;
    static constexpr int q = Descriptor::q;

    explicit SmagorinskyMRTdynamics3D(T omega, const Velocity& force = {}, T cs = T(0.12))
        : mrt_(omega, force), cs_(cs) {}

    /// Relaxation rate of the molecular viscosity alone.
    T getOmega() const override { return mrt_.getOmega(); }
    void setOmega(T omega) override { mrt_.setOmega(omega); }
    T smagorinskyConstant() const { return cs_; }
    const Velocity& force() const { return mrt_.force(); }
    void setForce(const Velocity& f) { mrt_.setForce(f); }
    static T kinematicViscosity(T omega) {
        return ForcedMRTdynamics3D<T, Descriptor>::kinematicViscosity(omega);
    }

    T computeEquilibrium(int iPop, T rho, const Velocity& u, T uSqr) const override {
        return mrt_.computeEquilibrium(iPop, rho, u, uSqr);
    }
    T computeDensity(const Cell<T, Descriptor>& cell) const override {
        return mrt_.computeDensity(cell);
    }
    void computeVelocity(const Cell<T, Descriptor>& cell, Velocity& u) const override {
        mrt_.computeVelocity(cell, u);
    }

    void collide(Cell<T, Descriptor>& cell) const override {
        mrt_.collideWith(cell, [this](T rho, const std::array<T, q>& n) {
            return effectiveOmega(rho, n);
        });
    }

    /// Relaxation rate including the eddy viscosity. `n` holds the non-equilibrium
    /// populations, without the share of the forcing.
    T effectiveOmega(T rho, const std::array<T, q>& n) const {
        const T omega0 = mrt_.getOmega();
        const T k = T(18) * std::sqrt(T(2)) * cs_ * cs_ * stressNorm(n) / rho;
        // 1 / tau, arranged so that k = 0 returns omega0 without rounding.
        return omega0 * (T(2) / (T(1) + std::sqrt(T(1) + k * omega0 * omega0)));
    }

private:
    /// |Pi| of the non-equilibrium populations.
    static T stressNorm(const std::array<T, q>& n) {
        T xx = T(0), yy = T(0), zz = T(0), xy = T(0), yz = T(0), xz = T(0);
        for (int i = 0; i < q; ++i) {
            const T cx = static_cast<T>(Descriptor::c[i][0]);
            const T cy = static_cast<T>(Descriptor::c[i][1]);
            const T cz = static_cast<T>(Descriptor::c[i][2]);
            xx += n[i] * cx * cx;
            yy += n[i] * cy * cy;
            zz += n[i] * cz * cz;
            xy += n[i] * cx * cy;
            yz += n[i] * cy * cz;
            xz += n[i] * cx * cz;
        }
        return std::sqrt(xx * xx + yy * yy + zz * zz + T(2) * (xy * xy + yz * yz + xz * xz));
    }

    ForcedMRTdynamics3D<T, Descriptor> mrt_;
    T cs_;
};

}  // namespace cyberfluids
