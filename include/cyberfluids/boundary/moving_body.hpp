#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

#include "cyberfluids/boundary/bounce_back.hpp"
#include "cyberfluids/boundary/domain_sides.hpp"
#include "cyberfluids/boundary/momentum_exchange.hpp"
#include "cyberfluids/core/flags.hpp"
#include "cyberfluids/core/populations.hpp"
#include "cyberfluids/geometry/voxel_field.hpp"
#include "cyberfluids/physics/rigid_body.hpp"

namespace cyberfluids::boundary {

/// A rigid body in a FreeSurfaceFlow, moved by the water and by outside forces.
///
/// Lattice units, in cell coordinates: the centre of cell (x, y, z) is at (x, y, z). The
/// shape is a signed-distance field about the centre of mass, with lengths in cells. It
/// is sampled at the current position and never voxelized again. Give it a spacing of half
/// a cell or less, which keeps edges sharp, and let it extend at least two cells beyond the
/// surface of the body.
///
/// See openspec/specs/boundary-conditions/spec.md.
class MovingBody {
    using Vec3 = physics::Vec3;
    using Index3 = std::array<std::int64_t, 3>;

public:
    MovingBody(geometry::VoxelField shape, const physics::RigidBody& body,
               const physics::RigidState& state)
        : shape_(std::move(shape)), body_(body), state_(state) {
        if (std::min({shape_.nx, shape_.ny, shape_.nz}) < 2)
            throw std::invalid_argument("MovingBody: the shape needs at least 2 samples per axis");
    }

    const physics::RigidState& state() const { return state_; }
    physics::RigidState& state() { return state_; }
    const physics::RigidBody& body() const { return body_; }
    /// Force of the water on the body in the last step, and its torque about the centre of
    /// mass. For a floating body it includes buoyancy but not the body's weight.
    const physics::Wrench& waterForce() const { return water_; }

    /// Continue from a saved state. `water` is the `waterForce()` of the last step.
    void resume(const physics::RigidState& state, const physics::Wrench& water) {
        state_ = state;
        water_ = water;
        started_ = true;
    }

    /// Signed distance from `point` to the surface of the body, negative inside.
    double distance(const Vec3& point) const {
        const Vec3 local = state_.toBody({point[0] - state_.position[0],
                                          point[1] - state_.position[1],
                                          point[2] - state_.position[2]});
        const std::array<int, 3> n{shape_.nx, shape_.ny, shape_.nz};
        std::array<int, 3> low{};
        Vec3 weight{};
        double outside = 0;
        for (int a = 0; a < 3; ++a) {
            const double s = (local[a] - shape_.origin[a]) / shape_.spacing;
            const double inside = std::clamp(s, 0.0, n[a] - 1.0);
            outside += (s - inside) * (s - inside);
            low[a] = std::min(static_cast<int>(inside), n[a] - 2);
            weight[a] = inside - low[a];
        }
        return interpolate(low, weight) + std::sqrt(outside) * shape_.spacing;
    }

    /// Mark the cells inside the body. Call it before `flow.initialize`.
    template <class Flow>
    void place(Flow& flow) const {
        forEachCell(flow.domain(), box(flow.domain()), [&](std::int64_t c, const Index3& p) {
            if (distance(centre(p)) < 0) flow.surface().flags.set(c, CellFlag::Body);
        });
    }

    /// Advance the water and the body by one step. `outside` is every other force on the
    /// body, such as its weight, and its torque about the centre of mass.
    template <class Flow>
    void step(Flow& flow, const physics::Wrench& outside = {}) {
        const physics::Wrench before = water_;
        flow.step([&] { water_ = exchangeMomentum(flow); });
        physics::Wrench total = outside;
        for (int a = 0; a < 3; ++a) {
            // The mean of two steps cancels the alternation of explicit coupling.
            const double share = started_ ? 0.5 : 1.0;
            total.force[a] += share * water_.force[a] + (1 - share) * before.force[a];
            total.torque[a] += share * water_.torque[a] + (1 - share) * before.torque[a];
        }
        started_ = true;
        const Box<3> old = box(flow.domain());
        body_.advance(state_, total);
        updateCells(flow, unite(old, box(flow.domain())));
    }

    /// How stiff the explicit coupling is: it must stay well below 1. `area` is the
    /// largest cross-section of the body in the water, in cells.
    double couplingRatio(double area) const { return area / (std::sqrt(3.0) * body_.mass()); }

private:
    static Vec3 centre(const Index3& p) {
        return {static_cast<double>(p[0]), static_cast<double>(p[1]), static_cast<double>(p[2])};
    }

    double interpolate(const std::array<int, 3>& low, const Vec3& weight) const {
        double sum = 0;
        for (int corner = 0; corner < 8; ++corner) {
            const int i = corner & 1, j = (corner >> 1) & 1, k = corner >> 2;
            const double w = (i ? weight[0] : 1 - weight[0]) * (j ? weight[1] : 1 - weight[1]) *
                             (k ? weight[2] : 1 - weight[2]);
            const auto at = shape_.index(low[0] + i, low[1] + j, low[2] + k);
            sum += w * shape_.distance[static_cast<std::size_t>(at)];
        }
        return sum;
    }

    /// The cells the shape can touch, with a margin of 2, cut to the domain.
    Box<3> box(const Domain& domain) const {
        const std::array<int, 3> n{shape_.nx, shape_.ny, shape_.nz};
        Vec3 middle{}, reach{};
        for (int a = 0; a < 3; ++a)
            middle[a] = shape_.origin[a] + 0.5 * (n[a] - 1) * shape_.spacing;
        middle = state_.toWorld(middle);
        for (int k = 0; k < 3; ++k) {
            Vec3 half{};
            half[k] = 0.5 * (n[k] - 1) * shape_.spacing;
            const Vec3 turned = state_.toWorld(half);
            for (int a = 0; a < 3; ++a) reach[a] += std::fabs(turned[a]);
        }
        Box<3> cells;
        for (int a = 0; a < 3; ++a) {
            const double at = state_.position[a] + middle[a];
            cells.lo[a] = std::max<std::int64_t>(std::llround(std::floor(at - reach[a])) - 2, 0);
            cells.hi[a] = std::min<std::int64_t>(std::llround(std::ceil(at + reach[a])) + 2,
                                                 domain.extent[a] - 1);
        }
        return cells;
    }
    static Box<3> unite(Box<3> a, const Box<3>& b) {
        for (int k = 0; k < 3; ++k) {
            a.lo[k] = std::min(a.lo[k], b.lo[k]);
            a.hi[k] = std::max(a.hi[k], b.hi[k]);
        }
        return a;
    }
    template <class Visit>
    static void forEachCell(const Domain& domain, const Box<3>& cells, Visit visit) {
        for (std::int64_t x = cells.lo[0]; x <= cells.hi[0]; ++x)
            for (std::int64_t y = cells.lo[1]; y <= cells.hi[1]; ++y)
                for (std::int64_t z = cells.lo[2]; z <= cells.hi[2]; ++z)
                    visit(domain.index(x, y, z), Index3{x, y, z});
    }

    /// Bounce populations off the actual surface instead of halfway along each link, and sum
    /// what the body receives. The planes of constant x run in parallel; adding them up in
    /// order keeps the result independent of the number of threads.
    template <class Flow>
    physics::Wrench exchangeMomentum(Flow& flow) const {
        const Box<3> cells = box(flow.domain());
        struct Plane {
            physics::Wrench wrench;
            double added = 0;
        };
        std::vector<Plane> planes(
            static_cast<std::size_t>(std::max<std::int64_t>(cells.hi[0] - cells.lo[0] + 1, 0)));
        Flow::BackendType::forEachIndex(std::int64_t(planes.size()), [&](std::int64_t k) {
            Box<3> plane = cells;
            plane.lo[0] = plane.hi[0] = cells.lo[0] + k;
            forEachCell(flow.domain(), plane, [&](std::int64_t c, const Index3& p) {
                if (isWet(flow.surface().flags[c]))
                    planes[k].added += bounce(flow, c, p, planes[k].wrench);
            });
        });
        physics::Wrench total;
        double added = 0;
        for (const Plane& plane : planes) {
            added += plane.added;
            for (int a = 0; a < 3; ++a) {
                total.force[a] += plane.wrench.force[a];
                total.torque[a] += plane.wrench.torque[a];
            }
        }
        flow.takeFromSurface(added);
        return total;
    }

    /// The links of one cell. Returns the water added to it.
    template <class Flow>
    double bounce(Flow& flow, std::int64_t c, const Index3& p, physics::Wrench& wrench) const {
        using D = typename Flow::DescriptorType;
        const auto& post = flow.postCollision();
        double added = 0;
        for (int back = 1; back < D::q; ++back) {  // `back` returns from the wall, `i` hits it
            const auto wallCell = pullSource<D>(flow.domain(), p, back);
            if (wallCell.cell < 0 || flow.surface().flags[wallCell.cell] != CellFlag::Body)
                continue;
            const int i = D::opposite[back];
            const Vec3 x = centre(p);
            const Vec3 link{double(D::c[i][0]), double(D::c[i][1]), double(D::c[i][2])};
            const double q = wallFraction(x, link);
            const Vec3 hit = along(x, link, q);
            const Vec3 u = state_.velocityAt(hit);

            const auto behind = pullSource<D>(flow.domain(), p, i);
            const bool open = behind.cell >= 0 && isWet(flow.surface().flags[behind.cell]);
            const double term = movingWallTerm<double, D, 3>(back, density(post, c), u);
            const double value = interpolatedBounceBack<double>(
                open ? q : std::max(q, 0.5), post(i, c),
                open ? post(behind.direction, behind.cell) : 0.0, post(back, c), term);
            added += flow.returnFromWall(c, back, value);

            auto force = linkForce<D>(i, post(i, c), value, u);
            const bool full = flow.surface().flags[c] == CellFlag::Fluid;
            const Vec3 offset = pressureOffset<D>(i, q, hit, flow.dynamics().force());
            for (int a = 0; a < 3; ++a)
                force[a] = (full ? 1.0 : flow.clampedFill(c)) * (force[a] + offset[a]);
            wrench.add(force, {hit[0] - state_.position[0], hit[1] - state_.position[1],
                               hit[2] - state_.position[2]});
        }
        return added;
    }
    /// Bounce-back passes on the pressure halfway along the link. Under gravity, the pressure
    /// at the wall itself differs. Without this correction buoyancy changes in steps of one
    /// layer of cells as a flat hull rises or sinks. Pressure acts along the normal, so only
    /// that part of the link counts; otherwise vertical sides would feel a vertical force.
    template <LatticeDescriptor D, class Force>
    Vec3 pressureOffset(int i, double q, const Vec3& hit, const Force& gravity) const {
        const Vec3 n = normal(hit);
        double fall = 0, across = 0;
        for (int a = 0; a < 3; ++a) {
            fall += D::c[i][a] * gravity[a];
            across += D::c[i][a] * n[a];
        }
        const double size = 2 * D::t[i] * D::invCs2 * fall * (q - 0.5) * across;
        return {size * n[0], size * n[1], size * n[2]};
    }
    Vec3 normal(const Vec3& point) const {
        Vec3 n{};
        for (int a = 0; a < 3; ++a) {
            Vec3 ahead = point, behind = point;
            ahead[a] += 0.5;
            behind[a] -= 0.5;
            n[a] = distance(ahead) - distance(behind);
        }
        const double length = std::hypot(n[0], n[1], n[2]);
        if (length > 0)
            for (double& v : n) v /= length;
        return n;
    }
    template <class T, LatticeDescriptor D>
    static double density(const PopulationField<T, D>& f, std::int64_t c) {
        double rho = 0;
        for (int i = 0; i < D::q; ++i) rho += f(i, c);
        return rho;
    }
    static Vec3 along(const Vec3& from, const Vec3& link, double q) {
        return {from[0] + q * link[0], from[1] + q * link[1], from[2] + q * link[2]};
    }
    /// Where a link from the fluid cell at `from` meets the surface. Halving the interval is
    /// needed near edges, where the two ends of the link are closest to different faces and
    /// `linkFraction` is far off. Interpolating at the end keeps the result continuous.
    double wallFraction(const Vec3& from, const Vec3& link) const {
        double outside = 0, inside = 1;
        double phiOutside = distance(from), phiInside = distance(along(from, link, 1));
        if (!(phiOutside > 0 && phiInside < 0)) return 0.5;
        for (int k = 0; k < 5; ++k) {
            const double middle = 0.5 * (outside + inside);
            const double phi = distance(along(from, link, middle));
            (phi < 0 ? inside : outside) = middle;
            (phi < 0 ? phiInside : phiOutside) = phi;
        }
        return outside + (inside - outside) * linkFraction(phiOutside, phiInside);
    }

    /// Cover the cells the body moved into and fill the ones it left.
    template <class Flow>
    void updateCells(Flow& flow, const Box<3>& cells) const {
        std::vector<Index3> uncovered;
        forEachCell(flow.domain(), cells, [&](std::int64_t c, const Index3& p) {
            const bool was = flow.surface().flags[c] == CellFlag::Body;
            const bool is = distance(centre(p)) < 0;
            if (is && !was && flow.surface().flags[c] != CellFlag::Solid)
                flow.emptyCell(c, CellFlag::Body);
            if (was && !is) uncovered.push_back(p);
        });
        // Look at all of them before changing any, so the order does not matter.
        std::vector<Refill> refills;
        for (const Index3& p : uncovered) refills.push_back(refillFor(flow, p));
        for (std::size_t k = 0; k < uncovered.size(); ++k) {
            const std::int64_t c = flow.domain().index(uncovered[k][0], uncovered[k][1],
                                                       uncovered[k][2]);
            const Refill& r = refills[k];
            if (r.flag == CellFlag::Gas)
                flow.emptyCell(c, CellFlag::Gas);
            else
                flow.fillCell(c, r.flag, r.fill, r.density, state_.velocityAt(centre(uncovered[k])));
        }
        if (!uncovered.empty()) closeInterface(flow, cells);
    }

    struct Refill {
        CellFlag flag = CellFlag::Gas;
        double fill = 0, density = 1;
    };
    /// What the body leaves behind: water below the surface, a part-filled cell at it.
    template <class Flow>
    static Refill refillFor(const Flow& flow, const Index3& p) {
        using D = typename Flow::DescriptorType;
        const auto& gravity = flow.dynamics().force();
        double density = 0, wet = 0, levelFill = 0, level = 0;
        bool gas = false;
        for (int i = 1; i < D::q; ++i) {
            const auto from = pullSource<D>(flow.domain(), p, i);
            if (from.cell < 0 || isObstacle(flow.surface().flags[from.cell])) continue;
            const CellFlag flag = flow.surface().flags[from.cell];
            gas = gas || flag == CellFlag::Gas;
            const double fill = flag == CellFlag::Fluid ? 1.0 : flow.clampedFill(from.cell);
            const double vertical = gravity[0] * D::c[i][0] + gravity[1] * D::c[i][1] +
                                    gravity[2] * D::c[i][2];
            if (vertical == 0) levelFill += fill, level += 1;
            if (isWet(flag)) density += flow.density(from.cell), wet += 1;
        }
        if (wet == 0) return {};
        density /= wet;
        const double fill = level > 0 ? levelFill / level : 1.0;
        if (!gas && fill > 0.999) return {CellFlag::Fluid, 1, density};
        return {CellFlag::Interface, fill, density};
    }

    /// Liquid must not touch gas: turn exposed liquid cells into interface.
    template <class Flow>
    static void closeInterface(Flow& flow, const Box<3>& cells) {
        using D = typename Flow::DescriptorType;
        forEachCell(flow.domain(), cells, [&](std::int64_t c, const Index3& p) {
            if (flow.surface().flags[c] != CellFlag::Fluid) return;
            for (int i = 1; i < D::q; ++i) {
                const auto from = pullSource<D>(flow.domain(), p, i);
                if (from.cell < 0 || flow.surface().flags[from.cell] != CellFlag::Gas) continue;
                flow.surface().flags.set(c, CellFlag::Interface);
                return;
            }
        });
    }

    geometry::VoxelField shape_;
    physics::RigidBody body_;
    physics::RigidState state_;
    physics::Wrench water_;
    bool started_ = false;
};

}  // namespace cyberfluids::boundary
