#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <utility>
#include <vector>

#include "cyberfluids/backend/backend.hpp"
#include "cyberfluids/boundary/domain_sides.hpp"
#include "cyberfluids/core/cell.hpp"
#include "cyberfluids/core/free_surface.hpp"
#include "cyberfluids/core/populations.hpp"

namespace cyberfluids {

/// Liquid with a free surface on a 3D lattice: volume of fluid with a single phase, after
/// Koerner et al. (2005). The air is not simulated; it only sets the pressure at the
/// surface. `Dyn` is the collision model and carries the uniform force (gravity).
///
/// One step: collide; stream, rebuilding the populations that would come from the air and
/// counting the mass that crosses each link; then convert the cells that have filled up or
/// run empty. See openspec/specs/physical-models/spec.md.
template <class Dyn, LatticeDescriptor Descriptor, class Backend = backend::Default,
          class T = double>
class FreeSurfaceFlow {
    using D = Descriptor;
    using Velocity = std::array<T, 3>;

public:
    using BackendType = Backend;
    using DescriptorType = Descriptor;
    static constexpr T gasDensity = T(1);
    /// How far past full or empty an interface cell goes before it is converted. Stops
    /// cells from switching back and forth.
    static constexpr T conversionMargin = T(1e-3);
    /// Share of the displaced water that the surface receives per step.
    static constexpr T displacedRelease = T(0.01);

    FreeSurfaceFlow(const boundary::Domain& domain, Dyn dynamics)
        : domain_(domain),
          dyn_(std::move(dynamics)),
          surface_(domain.extent[0], domain.extent[1], domain.extent[2]),
          f_(domain.ncells()),
          post_(domain.ncells()),
          nextFlags_(domain.extent[0], domain.extent[1], domain.extent[2]),
          change_(static_cast<std::size_t>(domain.ncells()), Change::None),
          excess_(static_cast<std::size_t>(domain.ncells()), T(0)) {}

    /// Fill the domain. `fillAt(x, y, z)` is the filled fraction of a cell, `densityAt` and
    /// `velocityAt` its state. Cells flagged as obstacles beforehand are left alone.
    template <class FillAt, class DensityAt, class VelocityAt>
    void initialize(FillAt fillAt, DensityAt densityAt, VelocityAt velocityAt) {
        for (std::int64_t c = 0; c < domain_.ncells(); ++c) {
            const auto p = domain_.position(c);
            if (isObstacle(surface_.flags[c])) continue;
            const T fill = std::clamp(static_cast<T>(fillAt(p[0], p[1], p[2])), T(0), T(1));
            surface_.flags.set(c, fill <= T(0)   ? CellFlag::Gas
                                  : fill < T(1) ? CellFlag::Interface
                                                : CellFlag::Fluid);
            const T rho = densityAt(p[0], p[1], p[2]);
            setEquilibrium(c, rho, velocityAt(p[0], p[1], p[2]));
            setMass(c, fill * rho, rho);
        }
        // Close the interface layer: liquid must not touch gas.
        for (std::int64_t c = 0; c < domain_.ncells(); ++c) {
            const bool exposed = surface_.flags[c] == CellFlag::Fluid &&
                                 anyNeighbour(c, [this](std::int64_t n) {
                                     return surface_.flags[n] == CellFlag::Gas;
                                 });
            nextFlags_.set(c, exposed ? CellFlag::Interface : surface_.flags[c]);
        }
        std::swap(surface_.flags, nextFlags_);
    }

    void step() {
        step([] {});
    }
    /// A step that calls `afterStreaming()` before full and empty cells are converted, when
    /// populations at moving walls can still be corrected with `returnFromWall`.
    template <class AfterStreaming>
    void step(AfterStreaming afterStreaming) {
        collide();
        stream();
        afterStreaming();
        convertCells();
    }

    /// Move the state of a wet cell a fraction `weight` of the way to the equilibrium of the
    /// given density and velocity.
    void relax(std::int64_t c, T weight, T rho, const Velocity& u) {
        const Velocity bare = withoutHalfForce(rho, u);
        const T uSqr = bare[0] * bare[0] + bare[1] * bare[1] + bare[2] * bare[2];
        for (int i = 0; i < D::q; ++i)
            f_(i, c) += weight * (dyn_.computeEquilibrium(i, rho, bare, uSqr) - f_(i, c));
        const T fill = surface_.flags[c] == CellFlag::Fluid ? T(1) : fillData()[c];
        setMass(c, fill * density(c), density(c));
    }
    /// Fill an interface cell by a further `fraction` of its volume, or drain it.
    void addWater(std::int64_t c, T fraction) {
        const T rho = density(c);
        setMass(c, massData()[c] + fraction * rho, rho);
    }

    /// Replace population `i` of a wet cell, which came back from a moving wall. Returns the
    /// water this added to the cell; pass the sum over all cells to `takeFromSurface`.
    T returnFromWall(std::int64_t c, int i, T value) {
        const T share = surface_.flags[c] == CellFlag::Fluid ? T(1) : clampedFill(c);
        const T added = share * (value - f_(i, c));
        f_(i, c) = value;
        massData()[c] += added;
        return added;
    }
    /// Take water from the whole surface over the next steps, or give it if negative. It
    /// keeps the total mass constant when a moving wall adds or removes water.
    void takeFromSurface(T mass) { surface_.displaced -= mass; }

    /// Turn a cell into an obstacle or gas. Its water goes to the surface.
    void emptyCell(std::int64_t c, CellFlag flag) {
        takeFromSurface(-massData()[c]);
        setMass(c, T(0), T(1));
        surface_.flags.set(c, flag);
    }
    /// Turn an obstacle or gas cell into a wet one, with water taken from the surface.
    void fillCell(std::int64_t c, CellFlag flag, T fill, T rho, const Velocity& u) {
        surface_.flags.set(c, flag);
        setEquilibrium(c, rho, u);
        setMass(c, fill * rho, rho);
        takeFromSurface(fill * rho);
    }
    T clampedFill(std::int64_t c) const { return std::clamp(fillData()[c], T(0), T(1)); }

    const boundary::Domain& domain() const { return domain_; }
    FreeSurface<T>& surface() { return surface_; }
    const FreeSurface<T>& surface() const { return surface_; }
    PopulationField<T, D>& populations() { return f_; }
    const PopulationField<T, D>& populations() const { return f_; }
    /// Populations after the last collision, before streaming.
    const PopulationField<T, D>& postCollision() const { return post_; }
    Dyn& dynamics() { return dyn_; }
    const Dyn& dynamics() const { return dyn_; }

    T density(std::int64_t c) const {
        T rho = T(0);
        for (int i = 0; i < D::q; ++i) rho += f_(i, c);
        return rho;
    }
    /// Zero in cells without liquid.
    Velocity velocity(std::int64_t c) const {
        return isWet(surface_.flags[c]) ? velocityOf(f_, c, T(0.5)) : Velocity{};
    }
    T totalMass() const {
        const T* m = massData();
        return std::accumulate(m, m + domain_.ncells(), surface_.unassigned + surface_.displaced);
    }
    /// Filled cells above (x, y), which is the surface height if the column is connected.
    T columnHeight(std::int64_t x, std::int64_t y) const {
        T h = T(0);
        for (std::int64_t z = 0; z < domain_.extent[2]; ++z)
            h += surface_.flags(x, y, z) == CellFlag::Fluid ? T(1) : surface_.fill(x, y, z);
        return h;
    }

private:
    enum class Change : std::uint8_t { None, ToFluid, ToGas, Orphaned };

    T* massData() { return surface_.mass.array().template typed_data<T>(); }
    const T* massData() const { return surface_.mass.array().template typed_data<T>(); }
    T* fillData() { return surface_.fill.array().template typed_data<T>(); }
    const T* fillData() const { return surface_.fill.array().template typed_data<T>(); }
    void setMass(std::int64_t c, T mass, T rho) {
        massData()[c] = mass;
        fillData()[c] = mass / rho;
    }
    /// Velocity from the momentum of `f` plus `halfForce` times the force: +1/2 before
    /// collision, -1/2 after it.
    Velocity velocityOf(const PopulationField<T, D>& f, std::int64_t c, T halfForce) const {
        T rho = T(0);
        Velocity u{};
        for (int i = 0; i < D::q; ++i) {
            rho += f(i, c);
            for (int a = 0; a < 3; ++a) u[a] += f(i, c) * static_cast<T>(D::c[i][a]);
        }
        for (int a = 0; a < 3; ++a) u[a] = (u[a] + halfForce * dyn_.force()[a]) / rho;
        return u;
    }
    Velocity withoutHalfForce(T rho, Velocity u) const {
        for (int a = 0; a < 3; ++a) u[a] -= T(0.5) * dyn_.force()[a] / rho;
        return u;
    }
    /// Equilibrium populations whose velocity, including the half force, is `u`.
    void setEquilibrium(std::int64_t c, T rho, const Velocity& velocity) {
        const Velocity u = withoutHalfForce(rho, velocity);
        const T uSqr = u[0] * u[0] + u[1] * u[1] + u[2] * u[2];
        for (int i = 0; i < D::q; ++i) f_(i, c) = dyn_.computeEquilibrium(i, rho, u, uSqr);
    }

    /// Calls `visit(neighbour)` for every link from `c` to another cell of the domain.
    template <class Visit>
    void forEachNeighbour(std::int64_t c, Visit visit) const {
        const auto p = domain_.position(c);
        for (int i = 1; i < D::q; ++i) {
            const auto link = boundary::pullSource<D>(domain_, p, i);
            if (link.cell >= 0) visit(link.cell);
        }
    }
    template <class Test>
    bool anyNeighbour(std::int64_t c, Test test) const {
        bool found = false;
        forEachNeighbour(c, [&](std::int64_t n) { found = found || test(n); });
        return found;
    }

    void collide() {
        Backend::forEachIndex(domain_.ncells(), [this](std::int64_t c) {
            if (!isWet(surface_.flags[c])) return;
            for (int i = 0; i < D::q; ++i) post_(i, c) = f_(i, c);
            Cell<T, D> cell(&post_(0, c), post_.ncells(), nullptr);
            dyn_.collide(cell);
        });
    }

    void stream() {
        Backend::forEachIndex(domain_.ncells(), [this](std::int64_t c) {
            const CellFlag flag = surface_.flags[c];
            if (flag == CellFlag::Fluid) streamFluid(c);
            if (flag == CellFlag::Interface) streamInterface(c);
        });
    }

    void streamFluid(std::int64_t c) {
        const auto p = domain_.position(c);
        T rho = T(0);
        for (int i = 0; i < D::q; ++i) {
            const auto from = boundary::pullSource<D>(domain_, p, i);
            const bool wall = from.cell < 0 || isObstacle(surface_.flags[from.cell]);
            f_(i, c) = wall ? post_(D::opposite[i], c) : post_(from.direction, from.cell);
            rho += f_(i, c);
        }
        massData()[c] = rho;
    }

    /// The surface inside an interface cell: `normal` points to the gas, and `offset` is the
    /// distance from the cell centre to the surface along it. Below the surface, density
    /// rises by `gradient` per cell.
    struct Plane {
        Velocity normal{};
        T offset = T(0);
        T gradient = T(0);
    };
    Plane surfacePlane(std::int64_t c, const std::array<std::int64_t, 3>& p) const {
        const T fill = fillData()[c];
        Plane plane;
        for (int i = 1; i < D::q; ++i) {
            const auto link = boundary::pullSource<D>(domain_, p, i);
            const bool wall = link.cell < 0 || isObstacle(surface_.flags[link.cell]);
            const T there = wall ? fill : fillData()[link.cell];
            for (int a = 0; a < 3; ++a)
                plane.normal[a] += static_cast<T>(D::t[i]) * static_cast<T>(D::c[i][a]) * there;
        }
        const auto& n = plane.normal;  // the source lies along -c_i, hence no sign change
        const T length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (length < T(1e-6)) return {};
        for (T& v : plane.normal) v /= length;
        // Exact for a surface along the grid, a good estimate for a tilted one.
        plane.offset = (std::clamp(fill, T(0), T(1)) - T(0.5)) *
                       (std::fabs(n[0]) + std::fabs(n[1]) + std::fabs(n[2]));
        plane.gradient = densityGradient(plane, p);
        return plane;
    }
    /// Fit a straight line from the gas density at the surface to the full cells two links
    /// below it. Taking the gradient from the liquid, rather than from the body force alone,
    /// includes the acceleration of the water, without which waves run slow. The cells one
    /// link below are too close: a nearly empty cell would amplify their pressure noise.
    T densityGradient(const Plane& plane, const std::array<std::int64_t, 3>& p) const {
        T product = T(0), square = T(0), alongForce = T(0);
        for (int i = 1; i < D::q; ++i) {
            const T depth = plane.offset + T(2) * along(plane.normal, i);
            if (depth < T(1)) continue;
            const auto first = boundary::pullSource<D>(domain_, p, i);
            if (first.cell < 0) continue;
            const auto second = boundary::pullSource<D>(domain_, domain_.position(first.cell),
                                                        first.direction);
            if (second.cell < 0 || surface_.flags[second.cell] != CellFlag::Fluid) continue;
            T rho = T(0);
            for (int k = 0; k < D::q; ++k) rho += post_(k, second.cell);
            product += static_cast<T>(D::t[i]) * depth * (rho - gasDensity);
            square += static_cast<T>(D::t[i]) * depth * depth;
        }
        if (square > T(0)) return product / square;
        for (int a = 0; a < 3; ++a) alongForce += dyn_.force()[a] * plane.normal[a];
        return -static_cast<T>(D::invCs2) * alongForce;  // too shallow: assume hydrostatic
    }
    static T along(const Velocity& normal, int i) {
        T sum = T(0);
        for (int a = 0; a < 3; ++a) sum += static_cast<T>(D::c[i][a]) * normal[a];
        return sum;
    }
    /// Density to impose halfway along link `i` so that the pressure is that of the gas at
    /// the surface itself, not at the link's midpoint. Without this, the pressure in the
    /// liquid is off by up to one cell of depth.
    static T densityTowardsGas(const Plane& plane, int i) {
        return gasDensity - plane.gradient * (T(0.5) * along(plane.normal, i) - plane.offset);
    }

    void streamInterface(std::int64_t c) {
        const auto p = domain_.position(c);
        const Velocity u = velocityOf(post_, c, T(-0.5));
        const T uSqr = u[0] * u[0] + u[1] * u[1] + u[2] * u[2];
        const Plane plane = surfacePlane(c, p);
        const T fill = fillData()[c];  // neighbours read it, so it is updated later
        T mass = massData()[c];
        for (int i = 0; i < D::q; ++i) {
            const int back = D::opposite[i];
            const auto from = boundary::pullSource<D>(domain_, p, i);
            const CellFlag source = from.cell < 0 ? CellFlag::Solid : surface_.flags[from.cell];
            if (isObstacle(source)) {
                f_(i, c) = post_(back, c);
            } else if (source == CellFlag::Gas) {
                const T rho = densityTowardsGas(plane, back);
                f_(i, c) = dyn_.computeEquilibrium(i, rho, u, uSqr) +
                           dyn_.computeEquilibrium(back, rho, u, uSqr) - post_(back, c);
            } else {
                f_(i, c) = post_(from.direction, from.cell);
                const T area =
                    source == CellFlag::Fluid ? T(1) : T(0.5) * (fill + fillData()[from.cell]);
                mass += area * (f_(i, c) - post_(back, c));
            }
        }
        massData()[c] = mass;
    }

    /// Convert full and empty interface cells and keep the interface closed around them.
    /// Each pass writes only its own cell and reads only what earlier passes finished, so
    /// the result does not depend on the order of the cells.
    void convertCells() {
        const std::int64_t n = domain_.ncells();
        Backend::forEachIndex(n, [this](std::int64_t c) { markFullOrEmpty(c); });
        Backend::forEachIndex(n, [this](std::int64_t c) { nextFlags_.set(c, nextFlag(c)); });
        Backend::forEachIndex(n, [this](std::int64_t c) { applyChange(c); });
        const T spread = takeUnassigned();
        Backend::forEachIndex(n, [this, spread](std::int64_t c) { receiveExcess(c, spread); });
        std::swap(surface_.flags, nextFlags_);
    }

    void markFullOrEmpty(std::int64_t c) {
        change_[c] = Change::None;
        excess_[c] = T(0);
        if (!isWet(surface_.flags[c])) return;
        const T fill = massData()[c] / density(c);
        fillData()[c] = fill;
        if (surface_.flags[c] != CellFlag::Interface) return;
        if (fill > T(1) + conversionMargin)
            change_[c] = Change::ToFluid;
        else if (fill < -conversionMargin)
            change_[c] = Change::ToGas;
    }

    bool touchesNewFluid(std::int64_t c) const {
        return anyNeighbour(c, [this](std::int64_t n) { return change_[n] == Change::ToFluid; });
    }
    /// Emptying gives way to filling: a cell next to new fluid stays interface.
    bool becomesGas(std::int64_t c) const {
        return change_[c] == Change::ToGas && !touchesNewFluid(c);
    }
    CellFlag nextFlag(std::int64_t c) const {
        const CellFlag flag = surface_.flags[c];
        if (flag == CellFlag::Interface) {
            if (change_[c] == Change::ToFluid) return CellFlag::Fluid;
            return becomesGas(c) ? CellFlag::Gas : CellFlag::Interface;
        }
        const bool exposed =
            (flag == CellFlag::Gas && touchesNewFluid(c)) ||
            (flag == CellFlag::Fluid &&
             anyNeighbour(c, [this](std::int64_t n) { return becomesGas(n); }));
        return exposed ? CellFlag::Interface : flag;
    }

    void applyChange(std::int64_t c) {
        const CellFlag now = surface_.flags[c], next = nextFlags_[c];
        if (now == next) return;
        if (now == CellFlag::Gas) {
            fillFromNeighbours(c);
        } else if (now == CellFlag::Interface) {
            // Full: keep one cell's worth. Empty: keep nothing.
            const T kept = next == CellFlag::Fluid ? density(c) : T(0);
            offerExcess(c, massData()[c] - kept);
            massData()[c] = kept;
            fillData()[c] = next == CellFlag::Fluid ? T(1) : T(0);
        }
    }

    /// Start a new interface cell, still without mass, from the liquid around it.
    void fillFromNeighbours(std::int64_t c) {
        T rho = T(0), count = T(0);
        Velocity u{};
        const auto p = domain_.position(c);
        for (int i = 1; i < D::q; ++i) {
            const auto link = boundary::pullSource<D>(domain_, p, i);
            if (link.cell < 0 || !isWet(surface_.flags[link.cell])) continue;
            const Velocity un = velocityOf(f_, link.cell, T(0.5));
            // Beyond a free-slip side, the neighbour is a mirror image and so is its velocity.
            for (int a = 0; a < 3; ++a)
                u[a] += D::c[i][a] == D::c[link.direction][a] ? un[a] : -un[a];
            rho += density(link.cell);
            count += T(1);
        }
        for (T& v : u) v /= count;
        setEquilibrium(c, rho / count, u);
        setMass(c, T(0), T(1));
    }

    void offerExcess(std::int64_t c, T excess) {
        int takers = 0;
        forEachNeighbour(c, [&](std::int64_t n) { takers += nextFlags_[n] == CellFlag::Interface; });
        excess_[c] = takers > 0 ? excess / static_cast<T>(takers) : excess;
        if (takers == 0) change_[c] = Change::Orphaned;
    }
    /// Collects the mass nobody could take and returns the share of each interface cell.
    T takeUnassigned() {
        for (std::int64_t c = 0; c < domain_.ncells(); ++c)
            if (change_[c] == Change::Orphaned) surface_.unassigned += excess_[c];
        const T release = displacedRelease * surface_.displaced;
        surface_.displaced -= release;
        surface_.unassigned += release;
        if (surface_.unassigned == T(0)) return T(0);
        const auto count = nextFlags_.count(CellFlag::Interface);
        if (count == 0) return T(0);
        return std::exchange(surface_.unassigned, T(0)) / static_cast<T>(count);
    }
    void receiveExcess(std::int64_t c, T spread) {
        if (nextFlags_[c] != CellFlag::Interface) return;
        T received = spread;
        forEachNeighbour(c, [&](std::int64_t n) {
            if (change_[n] != Change::Orphaned) received += excess_[n];
        });
        setMass(c, massData()[c] + received, density(c));
    }

    boundary::Domain domain_;
    Dyn dyn_;
    FreeSurface<T> surface_;
    PopulationField<T, D> f_, post_;
    FlagField nextFlags_;
    std::vector<Change> change_;
    std::vector<T> excess_;
};

}  // namespace cyberfluids
