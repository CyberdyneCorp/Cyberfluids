// C ABI of the 3D wave tank (cf_wave_tank_*).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "capi_error.hpp"
#include "cyberfluids/capi.h"
#include "cyberfluids/solver/wave_tank3d.hpp"
#ifdef CYBERFLUIDS_WITH_GEOMETRY
#include "cyberfluids/geometry/cmg_loader.hpp"
#endif

namespace {

using cyberfluids::capi::guarded;
using cyberfluids::physics::RigidState;
using cyberfluids::physics::Vec3;
using cyberfluids::physics::Wrench;
using Tank = cyberfluids::solver::WaveTank3D<>;

Vec3 vec3(const double* v) { return {v[0], v[1], v[2]}; }

Tank::Wave toWave(const cf_wave& w, int order, bool developed) {
    return {.height = w.height, .period = w.period, .order = order, .phase = w.phase,
            .ramp = w.ramp, .developed = developed};
}
Tank::Body toBody(const cf_body& b) {
    if (b.free < 0 || b.free > 63) throw std::invalid_argument("cf_body: unknown free motion");
    return {.mass = b.mass, .inertia = vec3(b.inertia), .position = vec3(b.position),
            .free = static_cast<cyberfluids::physics::Dof>(b.free)};
}
cf_body_state toC(const RigidState& s, const Wrench& w) {
    cf_body_state out{};
    std::copy(s.position.begin(), s.position.end(), out.position);
    std::copy(s.orientation.begin(), s.orientation.end(), out.orientation);
    std::copy(s.velocity.begin(), s.velocity.end(), out.velocity);
    std::copy(s.angularVelocity.begin(), s.angularVelocity.end(), out.angular_velocity);
    std::copy(w.force.begin(), w.force.end(), out.force);
    std::copy(w.torque.begin(), w.torque.end(), out.torque);
    return out;
}

/// Sample a body of revolution every half cell, with a margin of three cells.
cyberfluids::geometry::VoxelField sampleProfile(const double* profile, int count, double dx) {
    if (!profile || count < 2) throw std::invalid_argument("the profile needs two points or more");
    std::vector<std::array<double, 2>> corners;
    double radius = 0, low = profile[1], high = profile[1];
    for (int i = 0; i < count; ++i) {
        corners.push_back({profile[2 * i], profile[2 * i + 1]});
        radius = std::max(radius, corners.back()[0]);
        low = std::min(low, corners.back()[1]);
        high = std::max(high, corners.back()[1]);
    }
    const double h = dx / 2, margin = 3 * dx;
    const int half = int(std::ceil((radius + margin) / h));
    const int layers = int(std::ceil((high - low + 2 * margin) / h)) + 1;
    return cyberfluids::geometry::voxelizeImplicit(
        2 * half + 1, 2 * half + 1, layers, h, {-half * h, -half * h, low - margin},
        cyberfluids::geometry::RevolvedProfile({0, 0, 0}, std::move(corners)));
}

cyberfluids::geometry::VoxelField loadMesh(const char* path, double dx) {
#ifdef CYBERFLUIDS_WITH_GEOMETRY
    return cyberfluids::geometry::loadAndVoxelize(path, {.spacing = dx / 2, .pad = 6});
#else
    (void)path, (void)dx;
    throw std::runtime_error("this build has no geometry support (-DCYBERFLUIDS_GEOMETRY=ON)");
#endif
}

template <class Body>
int status(Body&& body) {
    return guarded(-1, [&] {
        body();
        return 0;
    });
}

}  // namespace

struct cf_wave_tank {
    Tank impl;
    std::string warning;
};

extern "C" {

void cf_wave_tank_config_init(cf_wave_tank_config* config) {
    const Tank::Parameters p;
    *config = {};
    config->density = 1000;
    config->gravity = p.gravity;
    config->viscosity = p.viscosity;
    config->smagorinsky = p.smagorinsky;
    config->viscosity_floor = p.viscosityFloor;
}

cf_wave_tank* cf_wave_tank_create(const cf_wave_tank_config* c) {
    return guarded<cf_wave_tank*>(nullptr, [&] {
        const Tank::Parameters p{.size = vec3(c->size),
                                 .depth = c->depth,
                                 .symmetryY = c->symmetry_y != 0,
                                 .gravity = c->gravity,
                                 .viscosity = c->viscosity,
                                 .smagorinsky = c->smagorinsky,
                                 .viscosityFloor = c->viscosity_floor};
        return new cf_wave_tank{Tank(p, {.dx = c->dx, .dt = c->dt, .rho = c->density}), {}};
    });
}
void cf_wave_tank_destroy(cf_wave_tank* tank) { delete tank; }

int cf_wave_tank_set_wave(cf_wave_tank* tank, const cf_wave* wave, int order, int developed) {
    return status([&] { tank->impl.setWaves(toWave(*wave, order, developed != 0)); });
}
int cf_wave_tank_set_irregular_waves(cf_wave_tank* tank, const cf_wave* waves, int count,
                                     int developed) {
    return status([&] {
        std::vector<Tank::Wave> all;
        for (int i = 0; i < count; ++i) all.push_back(toWave(waves[i], 1, developed != 0));
        tank->impl.setWaves(all);
    });
}
int cf_wave_tank_set_zones(cf_wave_tank* tank, double ends, double side, double rate) {
    return status(
        [&] { tank->impl.setRelaxationZones({.ends = ends, .side = side, .rate = rate}); });
}

int cf_wave_tank_add_body_profile(cf_wave_tank* tank, const double* profile, int count,
                                  const cf_body* body) {
    return status([&] {
        tank->impl.addBody(sampleProfile(profile, count, tank->impl.units().dx), toBody(*body));
    });
}
int cf_wave_tank_add_body_mesh(cf_wave_tank* tank, const char* path, const cf_body* body) {
    return status(
        [&] { tank->impl.addBody(loadMesh(path, tank->impl.units().dx), toBody(*body)); });
}
int cf_wave_tank_body_state(const cf_wave_tank* tank, cf_body_state* out) {
    return status([&] { *out = toC(tank->impl.bodyState(), tank->impl.waterForce()); });
}
int cf_wave_tank_set_external_force(cf_wave_tank* tank, cf_external_force force, void* user) {
    return status([&] {
        if (!force) return tank->impl.setExternalForce(nullptr);
        tank->impl.setExternalForce([=](double time, const RigidState& s) {
            const cf_body_state state = toC(s, tank->impl.waterForce());
            Wrench w;
            force(time, &state, w.force.data(), w.torque.data(), user);
            return w;
        });
    });
}

int cf_wave_tank_run(cf_wave_tank* tank, int64_t steps) {
    return status([&] {
        if (steps < 0) throw std::invalid_argument("steps must not be negative");
        for (int64_t s = 0; s < steps; ++s) tank->impl.step();
    });
}
double cf_wave_tank_time(const cf_wave_tank* tank) { return tank->impl.time(); }
void cf_wave_tank_dims(const cf_wave_tank* tank, int64_t out_dims[3]) {
    const auto n = tank->impl.extent();
    std::copy(n.begin(), n.end(), out_dims);
}
int cf_wave_tank_surface_height(cf_wave_tank* tank, double* out) {
    return status([&] {
        const auto height = tank->impl.surfaceHeight();
        std::copy(height.begin(), height.end(), out);
    });
}
double cf_wave_tank_water_mass(cf_wave_tank* tank) {
    return guarded(std::numeric_limits<double>::quiet_NaN(),
                   [&] { return tank->impl.waterMass(); });
}
const char* cf_wave_tank_warning(cf_wave_tank* tank) {
    return guarded("", [&] {
        tank->warning = tank->impl.warning().value_or("");
        return tank->warning.c_str();
    });
}

int cf_wave_tank_write_vtk(cf_wave_tank* tank, const char* path, const double* low,
                           const double* high, int stride) {
    return status([&] {
        Tank::Region region;
        if (low) region.low = vec3(low);
        if (high) region.high = vec3(high);
        region.stride = stride;
        tank->impl.writeVtk(path, region);
    });
}
int cf_wave_tank_save_checkpoint(cf_wave_tank* tank, const char* path) {
    return status([&] { tank->impl.saveCheckpoint(path); });
}
int cf_wave_tank_load_checkpoint(cf_wave_tank* tank, const char* path) {
    return status([&] { tank->impl.loadCheckpoint(path); });
}

}  // extern "C"
