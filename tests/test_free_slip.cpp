/// Free-slip planes as symmetry planes: a duct cut at its centre plane(s) must
/// reproduce the full duct to rounding. Cutting both planes also exercises the edge
/// where two free-slip planes meet.

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <utility>

#include "cyberfluids/boundary/bounce_back.hpp"
#include "cyberfluids/boundary/free_slip.hpp"
#include "cyberfluids/core/descriptors.hpp"
#include "cyberfluids/core/lattice.hpp"
#include "cyberfluids/core/populations.hpp"
#include "cyberfluids/dynamics/mrt3d.hpp"
#include "cyberfluids/timestep/evolve.hpp"
#include "testing.hpp"

using namespace cyberfluids;
using D = descriptors::D3Q19;
using Dyn = ForcedMRTdynamics3D<double, D>;

namespace {
enum class Side { NoSlip, FreeSlip, Periodic };

/// Force-driven flow along x. The low sides of y and z are walls (or periodic); the
/// high sides are chosen by the caller.
class Duct {
public:
    Duct(std::int64_t ny, std::int64_t nz, Side highY, Side highZ)
        : n_{2, ny, nz}, high_{Side::Periodic, highY, highZ}, lattice_(2, ny, nz),
          scratch_(lattice_.ncells()),
          dyn_(std::make_shared<Dyn>(1.2, std::array<double, 3>{1e-5, 0, 0})) {
        lattice_.attributeDynamics(lattice_.getBoundingBox(), dyn_);
        for (std::int64_t c = 0; c < lattice_.ncells(); ++c)
            for (int i = 0; i < D::q; ++i) lattice_.populations()(i, c) = D::t[i];
    }

    void run(int steps) {
        for (int s = 0; s < steps; ++s) {
            collide(lattice_);
            for (std::int64_t c = 0; c < lattice_.ncells(); ++c)
                for (int i = 0; i < D::q; ++i) scratch_(i, c) = pull(i, c);
            std::swap(lattice_.populations(), scratch_);
        }
    }

    std::array<double, 3> velocity(std::int64_t y, std::int64_t z) {
        std::array<double, 3> u{};
        auto cell = lattice_.get(0, y, z);
        dyn_->computeVelocity(cell, u);
        return u;
    }

private:
    double pull(int i, std::int64_t c) const {
        std::array<std::int64_t, 3> s{c / (n_[1] * n_[2]), (c / n_[2]) % n_[1], c % n_[2]};
        int from = i;
        for (int a = 0; a < 3; ++a) {
            s[a] -= D::c[i][a];
            if (high_[a] == Side::Periodic)
                s[a] = (s[a] + n_[a]) % n_[a];
            else if (high_[a] == Side::FreeSlip && s[a] >= n_[a])
                boundary::reflectFreeSlip<D>(a, n_[a], s[a], from);
        }
        for (int a = 0; a < 3; ++a)
            if (s[a] < 0 || s[a] >= n_[a])
                return boundary::noSlipReflected(lattice_.populations(), i, c);
        return lattice_.populations()(from, (s[0] * n_[1] + s[1]) * n_[2] + s[2]);
    }

    std::array<std::int64_t, 3> n_;
    std::array<Side, 3> high_;
    BlockLattice3D<double, D> lattice_;
    PopulationField<double, D> scratch_;
    std::shared_ptr<Dyn> dyn_;
};

double worstDifference(Duct& full, Duct& cut, std::int64_t ny, std::int64_t nz) {
    double worst = 0;
    for (std::int64_t y = 0; y < ny; ++y)
        for (std::int64_t z = 0; z < nz; ++z) {
            const auto a = full.velocity(y, z), b = cut.velocity(y, z);
            for (int k = 0; k < 3; ++k) worst = std::max(worst, std::fabs(a[k] - b[k]));
        }
    return worst;
}
}  // namespace

int main() {
    // ---- Mirror table. ----------------------------------------------------
    for (int a = 0; a < 3; ++a)
        for (int i = 0; i < D::q; ++i) {
            const int m = boundary::mirror<D>[a][i];
            CF_CHECK(m >= 0 && boundary::mirror<D>[a][m] == i);
            for (int b = 0; b < 3; ++b) CF_CHECK(D::c[m][b] == (a == b ? -1 : 1) * D::c[i][b]);
        }

    // ---- Half channel: walls in y, periodic in z. --------------------------
    {
        Duct full(16, 2, Side::NoSlip, Side::Periodic), half(8, 2, Side::FreeSlip, Side::Periodic);
        full.run(4000);
        half.run(4000);
        CF_CHECK(full.velocity(8, 0)[0] > 1e-3);  // there is a flow to compare
        CF_CHECK_CLOSE(worstDifference(full, half, 8, 2), 0.0, 1e-10);
    }

    // ---- Quarter duct: walls in y and z, symmetry planes meeting at an edge. -
    {
        Duct full(16, 12, Side::NoSlip, Side::NoSlip), quarter(8, 6, Side::FreeSlip, Side::FreeSlip);
        full.run(2000);
        quarter.run(2000);
        CF_CHECK(full.velocity(8, 6)[0] > 5e-4);
        CF_CHECK_CLOSE(worstDifference(full, quarter, 8, 6), 0.0, 1e-10);
    }

    if (cftest::failures == 0) std::printf("free_slip: all checks passed\n");
    return cftest::failures;
}
