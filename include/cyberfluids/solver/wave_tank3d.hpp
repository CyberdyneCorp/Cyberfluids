#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <numpp/core/creation.hpp>
#include <numpp/io/npz.hpp>

#include "cyberfluids/backend/backend.hpp"
#include "cyberfluids/boundary/moving_body.hpp"
#include "cyberfluids/boundary/relaxation_zone.hpp"
#include "cyberfluids/core/descriptors.hpp"
#include "cyberfluids/core/units.hpp"
#include "cyberfluids/dynamics/smagorinsky.hpp"
#include "cyberfluids/geometry/voxel_field.hpp"
#include "cyberfluids/io/vtk_writer.hpp"
#include "cyberfluids/physics/rigid_body.hpp"
#include "cyberfluids/physics/waves.hpp"
#include "cyberfluids/timestep/free_surface.hpp"

namespace cyberfluids::solver {

/// A 3D tank of water with incoming waves and one floating or fixed body.
///
/// Everything here is in SI units. x runs along the waves and is 0 in the middle of the
/// tank, y is 0 in the middle, z is the height above the bed. With `symmetryY` only the
/// half `y > 0` is simulated; `size[1]` is then the width of that half, and forces and
/// masses are still those of the whole body.
///
/// Set waves, zones and a body first, then run. See openspec/specs/physical-models/spec.md.
template <class Backend = backend::Default>
class WaveTank3D {
    using D = descriptors::D3Q19;
    using Water = SmagorinskyMRTdynamics3D<double, D>;
    using Flow = FreeSurfaceFlow<Water, D, Backend, double>;
    using Vec3 = physics::Vec3;

public:
    struct Parameters {
        Vec3 size{};       ///< length, width and height of the tank
        double depth = 0;  ///< of still water
        bool symmetryY = false;
        double gravity = 9.81;
        double viscosity = 1e-6;
        double smagorinsky = 0.12;
        /// Lowest viscosity in lattice units. Real water is below what any grid can carry.
        double viscosityFloor = 1e-4;
    };
    struct Wave {
        double height = 0;
        double period = 0;
        int order = 2;          ///< of Stokes theory, 1 or 2
        double phase = 0;       ///< 0 puts a crest at x = 0 when t = 0
        double ramp = 0;        ///< time over which the wave grows
        bool developed = false;  ///< start with the wave already in the whole tank
    };
    /// Lengths of the bands that make and absorb waves, and their pull per second.
    struct Zones {
        double ends = 0;
        double side = 0;
        double rate = 4;
    };
    struct Body {
        double mass = 1;
        Vec3 inertia{1, 1, 1};  ///< principal moments about the body's axes
        Vec3 position{};        ///< of the centre of mass
        physics::Dof free = physics::Dof::All;
    };
    /// Force and torque on the body besides water and weight, from the time and its state.
    using ExternalForce = std::function<physics::Wrench(double, const physics::RigidState&)>;
    struct Record {
        double time;
        physics::RigidState body;
        physics::Wrench waterForce;
    };
    /// Part of the tank to write, in metres, and every how many cells.
    struct Region {
        Vec3 low{-1e300, -1e300, -1e300}, high{1e300, 1e300, 1e300};
        int stride = 1;
    };

    WaveTank3D(const Parameters& p, const Units& units)
        : p_((checkParameters(p, units), p)),
          units_(units),
          level_(units.toLength(p.depth)),
          gravity_(units.toAcceleration(p.gravity)),
          domain_(makeDomain(p, units)),
          flow_(domain_, makeWater(p, units)),
          wave_(physics::StillWater{gravity_}) {}

    // ---- Setting up ----

    void setWaves(const Wave& wave) {
        requireNotStarted("setWaves");
        wave_ = physics::StokesWave(latticeWave(wave));
        developed_ = wave.developed;
    }
    /// An irregular sea: the sum of linear waves.
    void setWaves(const std::vector<Wave>& waves) {
        requireNotStarted("setWaves");
        std::vector<physics::StokesWave::Parameters> components;
        for (const Wave& wave : waves) {
            components.push_back(latticeWave(wave));
            developed_ = developed_ || wave.developed;
        }
        wave_ = physics::IrregularSea(components);
    }
    void setRelaxationZones(const Zones& zones) {
        requireNotStarted("setRelaxationZones");
        std::vector<boundary::RelaxationZones::Band> bands;
        if (zones.ends > 0)
            for (const bool far : {false, true})
                bands.push_back({0, far, units_.toLength(zones.ends)});
        if (zones.side > 0) {
            bands.push_back({1, true, units_.toLength(zones.side)});
            if (!p_.symmetryY) bands.push_back({1, false, units_.toLength(zones.side)});
        }
        zones_.emplace(domain_, bands, zones.rate * units_.dt);
    }
    /// Add the body. `shape` is its signed distance in metres about the centre of mass.
    void addBody(geometry::VoxelField shape, const Body& body) {
        requireNotStarted("addBody");
        if (body_) throw std::logic_error("WaveTank3D: only one body is supported");
        using physics::Dof;
        if (p_.symmetryY && (body.position[1] != 0 ||
                             allows(body.free, Dof::Y | Dof::RotationX | Dof::RotationZ)))
            throw std::invalid_argument(
                "WaveTank3D: with symmetryY the body must sit at y = 0 and be free only in "
                "X, Z and RotationY");
        shape.spacing = units_.toLength(shape.spacing);
        for (double& o : shape.origin) o = units_.toLength(o);
        for (float& d : shape.distance) d = static_cast<float>(units_.toLength(d));

        const double massScale = units_.rho * std::pow(units_.dx, 3) * share();
        const double inertiaScale = massScale * units_.dx * units_.dx;
        physics::RigidBody::Parameters rigid{.mass = body.mass / massScale, .free = body.free};
        for (int a = 0; a < 3; ++a) rigid.inertia[a] = body.inertia[a] / inertiaScale;
        physics::RigidState state;
        state.position = toCells(body.position);
        body_.emplace(std::move(shape), physics::RigidBody(rigid), state);
        mass_ = body.mass;
    }
    /// Called once per step with the time and the state of the body.
    void setExternalForce(ExternalForce force) { external_ = std::move(force); }

    // ---- Running ----

    void step() {
        start();
        if (body_)
            body_->step(flow_, outsideForce());
        else
            flow_.step();
        ++steps_;
        if (!zones_) return;
        std::visit([&](const auto& wave) { zones_->apply(flow_, wave, level_, double(steps_)); },
                   wave_);
    }
    /// Run for `seconds`, and record the body every `recordEvery` seconds (0: never).
    std::vector<Record> runFor(double seconds, double recordEvery = 0) {
        const std::int64_t count = std::llround(units_.toTime(seconds));
        const std::int64_t every = std::llround(units_.toTime(recordEvery));
        std::vector<Record> records;
        for (std::int64_t s = 1; s <= count; ++s) {
            step();
            if (body_ && every > 0 && s % every == 0)
                records.push_back({time(), bodyState(), waterForce()});
        }
        return records;
    }

    double time() const { return units_.fromTime(static_cast<double>(steps_)); }
    std::int64_t steps() const { return steps_; }

    // ---- Reading results ----

    std::array<std::int64_t, 3> extent() const { return domain_.extent; }
    const Units& units() const { return units_; }
    /// Position of the centre of cell (x, y, z).
    Vec3 position(std::int64_t x, std::int64_t y, std::int64_t z) const {
        return fromCells({double(x), double(y), double(z)});
    }

    /// Height of the water above the bed, one value per (x, y) with y fastest.
    std::vector<double> surfaceHeight() {
        start();
        std::vector<double> height;
        for (std::int64_t x = 0; x < domain_.extent[0]; ++x)
            for (std::int64_t y = 0; y < domain_.extent[1]; ++y)
                height.push_back(units_.fromLength(flow_.columnHeight(x, y)));
        return height;
    }
    physics::RigidState bodyState() const {
        physics::RigidState state = requireBody().state();
        state.position = fromCells(state.position);
        for (double& v : state.velocity) v = units_.fromVelocity(v);
        for (double& w : state.angularVelocity) w /= units_.dt;
        return state;
    }
    /// Force of the water on the whole body in the last step, including buoyancy, and its
    /// torque about the centre of mass.
    physics::Wrench waterForce() const {
        physics::Wrench w = requireBody().waterForce();
        for (int a = 0; a < 3; ++a) {
            w.force[a] = share() * units_.fromForce(w.force[a]);
            w.torque[a] = share() * units_.fromTorque(w.torque[a]);
        }
        if (p_.symmetryY) w.force[1] = w.torque[0] = w.torque[2] = 0;  // cancelled by the other half
        return w;
    }
    /// Mass of water in the simulated part of the tank.
    double waterMass() {
        start();
        return flow_.totalMass() * units_.rho * std::pow(units_.dx, 3);
    }
    /// Why the settings may give poor results, or nothing.
    std::optional<std::string> warning() const {
        return units_.compressibilityWarning(p_.depth, p_.gravity);
    }
    Flow& flow() { return flow_; }

    // ---- Files ----

    /// Write fill level, pressure [Pa], velocity [m/s] and the body as VTK for ParaView.
    void writeVtk(const std::string& path) { writeVtk(path, Region{}); }
    void writeVtk(const std::string& path, const Region& region) {
        start();
        if (region.stride < 1) throw std::invalid_argument("WaveTank3D: stride must be positive");
        const Vec3 low = toCells(region.low), high = toCells(region.high);
        std::array<std::int64_t, 3> first{}, count{};
        for (int a = 0; a < 3; ++a) {
            const double top = static_cast<double>(domain_.extent[a] - 1);
            first[a] = static_cast<std::int64_t>(std::ceil(std::clamp(low[a], 0.0, top)));
            const auto last = static_cast<std::int64_t>(std::floor(std::clamp(high[a], 0.0, top)));
            count[a] = (last - first[a]) / region.stride + 1;
            if (last < first[a]) throw std::invalid_argument("WaveTank3D: the region is empty");
        }
        using Writer = io::VtkStructuredWriter<3>;
        const auto cell = [&](const typename Writer::Coord& c) {
            return domain_.index(first[0] + c[0] * region.stride, first[1] + c[1] * region.stride,
                                 first[2] + c[2] * region.stride);
        };
        Writer writer(count[0], count[1], count[2]);
        writer.setGeometry(position(first[0], first[1], first[2]),
                           units_.fromLength(region.stride));
        writer.addScalar("fill", [&](auto c) { return fillAt(cell(c)); });
        writer.addScalar("pressure", [&](auto c) { return pressureAt(cell(c)); });
        writer.addScalar("body", [&](auto c) {
            return flow_.surface().flags[cell(c)] == CellFlag::Body ? 1.0 : 0.0;
        });
        writer.addVector("velocity", [&](auto c) {
            auto u = flow_.velocity(cell(c));
            for (double& v : u) v = units_.fromVelocity(v);
            return u;
        });
        writer.write(path);
    }

    /// Save everything that changes during a run to a NumPy .npz file.
    void saveCheckpoint(const std::string& path) {
        start();
        const auto& s = flow_.surface();
        numpp::savez(path, {{"populations", flow_.populations().array()},
                            {"flags", s.flags.array()},
                            {"mass", s.mass.array()},
                            {"fill", s.fill.array()},
                            {"state", packState()}});
    }
    /// Continue from a checkpoint. The tank must have been set up exactly as the one that
    /// saved it. The run then continues bit for bit.
    void loadCheckpoint(const std::string& path) {
        start();
        auto file = numpp::load_npz(path);
        auto& s = flow_.surface();
        const std::vector<std::pair<const char*, numpp::ndarray*>> fields{
            {"populations", &flow_.populations().array()},
            {"flags", &s.flags.array()},
            {"mass", &s.mass.array()},
            {"fill", &s.fill.array()}};
        numpp::ndarray state = packState();
        // Check everything before changing anything.
        for (const auto& [name, target] : fields) requireSameShape(file, name, *target);
        requireSameShape(file, "state", state);
        const bool savedBody = file.at("state").template typed_data<double>()[1] != 0;
        if (savedBody != body_.has_value())
            throw std::runtime_error("WaveTank3D: the checkpoint and the tank differ in the body");
        for (const auto& [name, target] : fields) copyBytes(file.at(name), *target);
        copyBytes(file.at("state"), state);
        unpackState(state);
    }

private:
    static void checkParameters(const Parameters& p, const Units& units) {
        units.validate();
        const bool sizes = p.size[0] > 0 && p.size[1] > 0 && p.size[2] > 0;
        if (!sizes || !(p.depth > 0 && p.depth < p.size[2]))
            throw std::invalid_argument(
                "WaveTank3D: sizes must be positive and the water lower than the tank");
        if (!(p.gravity > 0 && p.viscosity >= 0 && p.viscosityFloor > 0))
            throw std::invalid_argument("WaveTank3D: gravity and viscosity must be positive");
    }
    static boundary::Domain makeDomain(const Parameters& p, const Units& units) {
        using boundary::Side;
        boundary::Domain domain;
        for (int a = 0; a < 3; ++a) {
            domain.extent[a] = std::max<std::int64_t>(std::llround(units.toLength(p.size[a])), 1);
            domain.low[a] = domain.high[a] = Side::FreeSlip;
        }
        return domain;
    }
    static Water makeWater(const Parameters& p, const Units& units) {
        const double nu = std::max(units.toViscosity(p.viscosity), p.viscosityFloor);
        return Water(1 / (3 * nu + 0.5), {0, 0, -units.toAcceleration(p.gravity)}, p.smagorinsky);
    }

    /// How many times the simulated part makes up the whole.
    double share() const { return p_.symmetryY ? 2 : 1; }
    Vec3 corner() const {
        const auto& n = domain_.extent;
        return {-0.5 * double(n[0]), p_.symmetryY ? 0.0 : -0.5 * double(n[1]), 0.0};
    }
    Vec3 toCells(const Vec3& p) const {
        const Vec3 low = corner();
        Vec3 out{};
        for (int a = 0; a < 3; ++a) out[a] = units_.toLength(p[a]) - low[a] - 0.5;
        return out;
    }
    Vec3 fromCells(const Vec3& c) const {
        const Vec3 low = corner();
        Vec3 out{};
        for (int a = 0; a < 3; ++a) out[a] = units_.fromLength(c[a] + 0.5 + low[a]);
        return out;
    }

    /// The zones measure x from the side of the tank, so the phase is moved there.
    physics::StokesWave::Parameters latticeWave(const Wave& wave) const {
        physics::StokesWave::Parameters p{.height = units_.toLength(wave.height),
                                          .period = units_.toTime(wave.period),
                                          .depth = level_,
                                          .gravity = gravity_,
                                          .order = wave.order,
                                          .phase = wave.phase,
                                          .ramp = units_.toTime(wave.ramp)};
        p.phase += physics::StokesWave(p).wavenumber() * corner()[0];
        return p;
    }

    void requireNotStarted(const char* what) const {
        if (started_)
            throw std::logic_error(std::string("WaveTank3D: call ") + what + " before running");
    }
    const boundary::MovingBody& requireBody() const {
        if (!body_) throw std::logic_error("WaveTank3D: there is no body");
        return *body_;
    }

    /// Fill the tank, the first time it is needed.
    void start() {
        if (started_) return;
        started_ = true;
        if (body_) body_->place(flow_);
        const physics::StillWater still{gravity_};
        if (developed_)
            std::visit([&](const auto& wave) { fill(wave); }, wave_);
        else
            fill(still);
    }
    template <class Wave_>
    void fill(const Wave_& wave) {
        const auto at = [&](auto x, auto z) {
            return wave.at(double(x) + 0.5, double(z) + 0.5 - level_, 0);
        };
        flow_.initialize(
            [&](auto x, auto, auto z) {
                return level_ + wave.elevation(double(x) + 0.5, 0) - double(z);
            },
            [&](auto x, auto, auto z) { return 1 + 3 * std::max(0.0, at(x, z).pressure); },
            [&](auto x, auto, auto z) {
                const auto state = at(x, z);
                return Vec3{state.u, 0, state.w};
            });
    }

    /// Weight and the user's force on the simulated part of the body, in lattice units.
    physics::Wrench outsideForce() const {
        physics::Wrench total;
        if (external_) total = external_(time(), bodyState());
        total.force[2] -= mass_ * p_.gravity;
        for (int a = 0; a < 3; ++a) {
            total.force[a] = units_.toForce(total.force[a]) / share();
            total.torque[a] = units_.toTorque(total.torque[a]) / share();
        }
        return total;
    }

    double fillAt(std::int64_t c) const {
        if (flow_.surface().flags[c] == CellFlag::Fluid) return 1;
        return flow_.clampedFill(c);
    }
    double pressureAt(std::int64_t c) const {
        if (!isWet(flow_.surface().flags[c])) return 0;
        return units_.fromPressure((flow_.density(c) - 1) / 3);
    }

    // ---- Checkpoint ----

    static constexpr std::int64_t stateSize = 23;
    numpp::ndarray packState() const {
        numpp::ndarray packed = numpp::zeros({stateSize}, numpp::kFloat64);
        double* out = packed.template typed_data<double>();
        const auto put = [&out](const auto& values) {
            for (const double v : values) *out++ = v;
        };
        const auto& s = flow_.surface();
        put(std::array<double, 4>{double(steps_), body_ ? 1.0 : 0.0, s.unassigned, s.displaced});
        if (!body_) return packed;
        put(body_->state().position);
        put(body_->state().orientation);
        put(body_->state().velocity);
        put(body_->state().angularVelocity);
        put(body_->waterForce().force);
        put(body_->waterForce().torque);
        return packed;
    }
    void unpackState(const numpp::ndarray& packed) {
        const double* in = packed.template typed_data<double>();
        const auto take = [&in](auto& values) {
            for (double& v : values) v = *in++;
        };
        std::array<double, 4> head{};
        take(head);
        steps_ = std::llround(head[0]);
        flow_.surface().unassigned = head[2];
        flow_.surface().displaced = head[3];
        if (!body_) return;
        physics::RigidState state;
        physics::Wrench water;
        take(state.position);
        take(state.orientation);
        take(state.velocity);
        take(state.angularVelocity);
        take(water.force);
        take(water.torque);
        if (steps_ > 0) body_->resume(state, water);
    }
    static void requireSameShape(const std::map<std::string, numpp::ndarray>& file,
                                 const std::string& name, const numpp::ndarray& expected) {
        const auto found = file.find(name);
        if (found == file.end() || found->second.shape() != expected.shape() ||
            found->second.dtype() != expected.dtype() || !found->second.c_contiguous())
            throw std::runtime_error("WaveTank3D: the checkpoint does not fit this tank (" + name +
                                     ")");
    }
    static void copyBytes(const numpp::ndarray& from, numpp::ndarray& to) {
        std::memcpy(to.bytes(), from.bytes(), static_cast<std::size_t>(from.nbytes()));
    }

    Parameters p_;
    Units units_;
    double level_, gravity_;
    boundary::Domain domain_;
    Flow flow_;
    std::variant<physics::StillWater, physics::StokesWave, physics::IrregularSea> wave_;
    std::optional<boundary::RelaxationZones> zones_;
    std::optional<boundary::MovingBody> body_;
    ExternalForce external_;
    double mass_ = 0;
    std::int64_t steps_ = 0;
    bool developed_ = false, started_ = false;
};

}  // namespace cyberfluids::solver
