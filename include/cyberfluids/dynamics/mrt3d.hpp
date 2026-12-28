#pragma once

#include <array>

#include "cyberfluids/core/cell.hpp"
#include "cyberfluids/core/descriptor.hpp"
#include "cyberfluids/core/descriptors.hpp"
#include "cyberfluids/core/dynamics.hpp"
#include "cyberfluids/dynamics/bgk.hpp"

namespace cyberfluids {

namespace detail::mrt3d {

/// D3Q19 moment basis on this project's velocity ordering (descriptors::D3Q19::c). Moment
/// order, with c^2 the squared speed:
///   0 rho, 1 e = c^2 - 1, 2 eps = 3c^4 - 6c^2 + 1, 3 jx, 4 qx = (3c^2 - 5) cx, 5 jy, 6 qy,
///   7 jz, 8 qz, 9 3pxx, 10 3pixx = (2c^2 - 3) 3pxx, 11 pww, 12 piww, 13 pxy, 14 pyz, 15 pxz,
///   16 mx, 17 my, 18 mz.
/// The rows are orthogonal under the lattice weights: sum_i t_i M[k][i] M[l][i] = 0. This
/// makes a fluid at rest stable for any rates between 0 and 2. The basis of d'Humieres
/// (2002) is orthogonal without the weights, and there noise grows once the viscosity is
/// below about 1e-3. Because the moment equilibria are taken as M*feq, relaxing every
/// non-conserved moment at omega reduces the operator to `f - omega(f - feq)` = BGK.
inline constexpr std::array<std::array<int, 19>, 19> M = {{
    {{1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}},
    {{-1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}},
    {{1, -2, -2, -2, -2, -2, -2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}},
    {{0, 1, -1, 0, 0, 0, 0, 1, -1, 1, -1, 1, -1, 1, -1, 0, 0, 0, 0}},
    {{0, -2, 2, 0, 0, 0, 0, 1, -1, 1, -1, 1, -1, 1, -1, 0, 0, 0, 0}},
    {{0, 0, 0, 1, -1, 0, 0, 1, -1, -1, 1, 0, 0, 0, 0, 1, -1, 1, -1}},
    {{0, 0, 0, -2, 2, 0, 0, 1, -1, -1, 1, 0, 0, 0, 0, 1, -1, 1, -1}},
    {{0, 0, 0, 0, 0, 1, -1, 0, 0, 0, 0, 1, -1, -1, 1, 1, -1, -1, 1}},
    {{0, 0, 0, 0, 0, -2, 2, 0, 0, 0, 0, 1, -1, -1, 1, 1, -1, -1, 1}},
    {{0, 2, 2, -1, -1, -1, -1, 1, 1, 1, 1, 1, 1, 1, 1, -2, -2, -2, -2}},
    {{0, -2, -2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, -2, -2, -2, -2}},
    {{0, 0, 0, 1, 1, -1, -1, 1, 1, 1, 1, -1, -1, -1, -1, 0, 0, 0, 0}},
    {{0, 0, 0, -1, -1, 1, 1, 1, 1, 1, 1, -1, -1, -1, -1, 0, 0, 0, 0}},
    {{0, 0, 0, 0, 0, 0, 0, 1, 1, -1, -1, 0, 0, 0, 0, 0, 0, 0, 0}},
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, -1, -1}},
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, -1, -1, 0, 0, 0, 0}},
    {{0, 0, 0, 0, 0, 0, 0, 1, -1, 1, -1, -1, 1, -1, 1, 0, 0, 0, 0}},
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, -1, -1, 1, -1, 1, 1, -1}},
    {{0, 0, 0, 0, 0, 0, 0, -1, 1, 1, -1, 0, 0, 0, 0, 1, -1, 1, -1}},
}};

/// 1 / sum_i t_i M[k][i]^2.
inline constexpr std::array<double, 19> invNorm = {1,   1.5, 0.5,  3,    1.5,  3,    1.5,
                                                   3,   1.5, 0.75, 0.75, 2.25, 2.25, 9,
                                                   9,   9,   4.5,  4.5,  4.5};

/// M by columns, and M^-1 = diag(t) M^T diag(invNorm) by rows of M. In both, the inner index
/// runs over contiguous memory, which lets the compiler vectorize the products below.
template <class T>
inline constexpr auto columns = [] {
    std::array<std::array<T, 19>, 19> m{};
    for (int k = 0; k < 19; ++k)
        for (int i = 0; i < 19; ++i) m[i][k] = static_cast<T>(M[k][i]);
    return m;
}();
template <class T>
inline constexpr auto inverse = [] {
    std::array<std::array<T, 19>, 19> m{};
    for (int k = 0; k < 19; ++k)
        for (int i = 0; i < 19; ++i)
            m[k][i] = static_cast<T>(descriptors::D3Q19::t[i] * M[k][i] * invNorm[k]);
    return m;
}();

/// M^-1 diag(rates) M n: the change of the populations when each moment of `n` relaxes at
/// its own rate.
template <class T>
std::array<T, 19> relaxed(const std::array<T, 19>& n, const std::array<T, 19>& rates) {
    std::array<T, 19> moments{}, change{};
    for (int i = 0; i < 19; ++i)
        for (int k = 0; k < 19; ++k) moments[k] += columns<T>[i][k] * n[i];
    for (int k = 0; k < 19; ++k) {
        const T moment = rates[k] * moments[k];
        for (int i = 0; i < 19; ++i) change[i] += inverse<T>[k][i] * moment;
    }
    return change;
}
}  // namespace detail::mrt3d

/// Multiple-relaxation-time (MRT) collision for D3Q19. Mirrors the D2Q9
/// MRTdynamics: map to moment space with M, relax each moment toward M*feq at
/// its own rate, and map back. Setting every free rate
/// to omega recovers BGK exactly. The five shear moments relax at omega and set
/// nu = cs2 (1/omega - 1/2). See openspec/specs/collision-dynamics/spec.md.
template <class T, LatticeDescriptor Descriptor>
class MRTdynamics3D final : public Dynamics<T, Descriptor> {
    static_assert(Descriptor::numPop == 19 && Descriptor::d == 3,
                  "MRTdynamics3D is implemented for D3Q19");

public:
    using Base = Dynamics<T, Descriptor>;
    using Velocity = typename Base::Velocity;
    static constexpr int q = 19;

    /// omega sets the shear viscosity; the free rates (energy se, energy-square
    /// seps, energy-flux sq, fourth-order spi, third-order sm) default to
    /// d'Humières stability values. Pass them all equal to omega to recover BGK.
    explicit MRTdynamics3D(T omega, T se = T(1.19), T seps = T(1.4), T sq = T(1.2),
                           T spi = T(1.4), T sm = T(1.98))
        : omega_(omega), se_(se), seps_(seps), sq_(sq), spi_(spi), sm_(sm) {}

    T getOmega() const override { return omega_; }
    void setOmega(T omega) override { omega_ = omega; }
    static T kinematicViscosity(T omega) {
        return BGKdynamics<T, Descriptor>::kinematicViscosity(omega);
    }

    T computeEquilibrium(int iPop, T rho, const Velocity& u, T uSqr) const override {
        return BGKdynamics<T, Descriptor>::equilibrium(iPop, rho, u, uSqr);
    }
    T computeDensity(const Cell<T, Descriptor>& cell) const override {
        T rho = T(0);
        for (int i = 0; i < q; ++i) rho += cell[i];
        return rho;
    }
    void computeVelocity(const Cell<T, Descriptor>& cell, Velocity& u) const override {
        T rho = T(0);
        Velocity jm{};
        for (int i = 0; i < q; ++i) {
            const T fi = cell[i];
            rho += fi;
            for (int a = 0; a < 3; ++a) jm[a] += fi * static_cast<T>(Descriptor::c[i][a]);
        }
        const T invRho = T(1) / rho;
        for (int a = 0; a < 3; ++a) u[a] = jm[a] * invRho;
    }

    void collide(Cell<T, Descriptor>& cell) const override {
        T rho = T(0);
        Velocity jm{};
        for (int i = 0; i < q; ++i) {
            const T fi = cell[i];
            rho += fi;
            for (int a = 0; a < 3; ++a) jm[a] += fi * static_cast<T>(Descriptor::c[i][a]);
        }
        const T invRho = T(1) / rho;
        Velocity u{jm[0] * invRho, jm[1] * invRho, jm[2] * invRho};
        const T uSqr = u[0] * u[0] + u[1] * u[1] + u[2] * u[2];

        std::array<T, q> n{};
        for (int i = 0; i < q; ++i)
            n[i] = cell[i] - BGKdynamics<T, Descriptor>::equilibrium(i, rho, u, uSqr);
        const auto change =
            detail::mrt3d::relaxed(n, rateVector(omega_, se_, seps_, sq_, spi_, sm_));
        for (int i = 0; i < q; ++i) cell[i] -= change[i];
    }

    /// Relaxation vector in moment order. Conserved moments (rho, jx, jy, jz)
    /// have rate 0 (their m-meq is identically 0, so BGK-reduction is exact).
    static std::array<T, q> rateVector(T omega, T se, T seps, T sq, T spi, T sm) {
        return {T(0), se,    seps,  T(0), sq,    T(0), sq,   T(0), sq,   omega,
                spi,  omega, spi,   omega, omega, omega, sm,  sm,   sm};
    }

private:
    T omega_, se_, seps_, sq_, spi_, sm_;
};

/// D3Q19 MRT with a uniform body force via moment-space Guo forcing:
///   m* = m - s(m - meq) + (1 - s/2) M S,
/// where S_i is the Guo population source (without the scalar prefactor, which
/// is applied per-moment as (1 - s_k/2)). Reduces to ForcedBGKdynamics exactly
/// when every free rate equals omega. See openspec/specs/collision-dynamics/spec.md.
template <class T, LatticeDescriptor Descriptor>
class ForcedMRTdynamics3D final : public Dynamics<T, Descriptor> {
    static_assert(Descriptor::numPop == 19 && Descriptor::d == 3,
                  "ForcedMRTdynamics3D is implemented for D3Q19");

public:
    using Base = Dynamics<T, Descriptor>;
    using Velocity = typename Base::Velocity;
    static constexpr int q = 19;
    static constexpr int d = 3;

    ForcedMRTdynamics3D(T omega, const Velocity& force, T se = T(1.19), T seps = T(1.4),
                        T sq = T(1.2), T spi = T(1.4), T sm = T(1.98))
        : omega_(omega), se_(se), seps_(seps), sq_(sq), spi_(spi), sm_(sm), force_(force) {}

    T getOmega() const override { return omega_; }
    void setOmega(T omega) override { omega_ = omega; }
    const Velocity& force() const { return force_; }
    void setForce(const Velocity& f) { force_ = f; }
    static T kinematicViscosity(T omega) {
        return BGKdynamics<T, Descriptor>::kinematicViscosity(omega);
    }

    T computeEquilibrium(int iPop, T rho, const Velocity& u, T uSqr) const override {
        return BGKdynamics<T, Descriptor>::equilibrium(iPop, rho, u, uSqr);
    }
    T computeDensity(const Cell<T, Descriptor>& cell) const override {
        T rho = T(0);
        for (int i = 0; i < q; ++i) rho += cell[i];
        return rho;
    }
    /// Physical (Guo half-force) velocity u = (sum_i f_i c_i + F/2)/rho.
    void computeVelocity(const Cell<T, Descriptor>& cell, Velocity& u) const override {
        T rho = T(0);
        Velocity jm{};
        for (int i = 0; i < q; ++i) {
            const T fi = cell[i];
            rho += fi;
            for (int a = 0; a < d; ++a) jm[a] += fi * static_cast<T>(Descriptor::c[i][a]);
        }
        const T invRho = T(1) / rho;
        for (int a = 0; a < d; ++a) u[a] = (jm[a] + T(0.5) * force_[a]) * invRho;
    }

    void collide(Cell<T, Descriptor>& cell) const override {
        collideWith(cell, [this](T, const auto&) { return omega_; });
    }

    /// Collide with a shear relaxation rate chosen per cell, for turbulence models.
    /// `localOmega(rho, n)` receives the non-equilibrium populations, without the share of
    /// the forcing: the forced scheme shifts f - feq by half a source even at rest.
    template <class LocalOmega>
    void collideWith(Cell<T, Descriptor>& cell, LocalOmega localOmega) const {
        std::array<T, q> f{};
        T rho = T(0);
        Velocity jm{};
        for (int i = 0; i < q; ++i) {
            const T fi = f[i] = cell[i];
            rho += fi;
            for (int a = 0; a < d; ++a) jm[a] += fi * static_cast<T>(Descriptor::c[i][a]);
        }
        const T invRho = T(1) / rho;
        Velocity u{};
        T uSqr = T(0);
        for (int a = 0; a < d; ++a) {
            u[a] = (jm[a] + T(0.5) * force_[a]) * invRho;  // half-force velocity
            uSqr += u[a] * u[a];
        }

        std::array<T, q> feq{};
        std::array<T, q> src{};  // Guo source S_i WITHOUT the (1-s/2) prefactor
        const T invCs2 = static_cast<T>(Descriptor::invCs2);
        for (int i = 0; i < q; ++i) {
            feq[i] = BGKdynamics<T, Descriptor>::equilibrium(i, rho, u, uSqr);
            T ciu = T(0);
            for (int a = 0; a < d; ++a) ciu += static_cast<T>(Descriptor::c[i][a]) * u[a];
            T s = T(0);
            for (int a = 0; a < d; ++a) {
                const T ci = static_cast<T>(Descriptor::c[i][a]);
                s += ((ci - u[a]) * invCs2 + ciu * invCs2 * invCs2 * ci) * force_[a];
            }
            src[i] = static_cast<T>(Descriptor::t[i]) * s;
        }

        // Each moment gains (1 - s/2) M S, so relaxing f - feq + S/2 and adding S is the same.
        std::array<T, q> n{};
        for (int i = 0; i < q; ++i) n[i] = f[i] - feq[i] + T(0.5) * src[i];
        const std::array<T, q> s = MRTdynamics3D<T, Descriptor>::rateVector(
            localOmega(rho, n), se_, seps_, sq_, spi_, sm_);
        const auto change = detail::mrt3d::relaxed(n, s);
        for (int i = 0; i < q; ++i) cell[i] = f[i] + src[i] - change[i];
    }

private:
    T omega_, se_, seps_, sq_, spi_, sm_;
    Velocity force_;
};

}  // namespace cyberfluids
