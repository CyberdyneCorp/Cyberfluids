// The uniform cf_sim_* interface (include/cyberfluids/capi.h): one self-describing
// handle over every solver. Each solver gets a small adapter that registers its
// fields, diagnostics and profile; everything below the adapters is shared.

#include <array>
#include <cmath>
#include <cstdint>
#include <exception>
#include <fstream>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "cyberfluids/capi.h"
#include "cyberfluids/dynamics/mrt.hpp"
#include "cyberfluids/dynamics/regularized.hpp"
#include "cyberfluids/dynamics/trt.hpp"
#include "cyberfluids/io/checkpoint.hpp"
#include "cyberfluids/io/vtk_writer.hpp"
#include "cyberfluids/physics/shan_chen_eos.hpp"
#include "cyberfluids/solver/lid_driven_cavity.hpp"
#include "cyberfluids/solver/multi_component_shan_chen_2d.hpp"
#include "cyberfluids/solver/poiseuille_channel.hpp"
#include "cyberfluids/solver/porous_flow_2d.hpp"
#include "cyberfluids/solver/rayleigh_benard.hpp"
#include "cyberfluids/solver/shan_chen_2d.hpp"
#include "cyberfluids/solver/wind_tunnel3d.hpp"
#ifdef CYBERFLUIDS_WITH_CUDA
#include "cyberfluids/solver/cuda/wind_tunnel_cuda.hpp"
#endif
#ifdef CYBERFLUIDS_WITH_OPENCL
#include "cyberfluids/solver/opencl/wind_tunnel_opencl.hpp"
#endif
#ifdef CYBERFLUIDS_WITH_GEOMETRY
#include "cyberfluids/geometry/cmg_loader.hpp"
#endif

using std::int64_t;

namespace cf = cyberfluids;
namespace solver = cyberfluids::solver;

/// Type-erased simulation. Adapters fill in the callbacks; the callbacks own the
/// solver through a shared_ptr.
struct cf_sim {
    using Dims = std::array<int64_t, 3>;
    using FieldFn = std::function<double(int64_t, int64_t, int64_t)>;
    using VectorFn = std::function<std::array<double, 3>(int64_t, int64_t, int64_t)>;

    struct Field {
        std::string name;
        FieldFn at;
    };
    struct Diagnostic {
        std::string name;
        std::function<double()> value;
    };
    struct Profile {
        std::string name;
        int64_t length = 0;
        std::function<double(int64_t)> value;
        std::function<double(int64_t)> reference;  // empty: no analytic solution
    };

    Dims dims{};
    int64_t steps = 0;
    std::function<void(int64_t)> run;
    std::vector<Field> fields;
    VectorFn velocity;  // empty: the solver exposes no velocity
    std::vector<Diagnostic> diagnostics;
    Profile profile;
    std::function<void(const std::string&)> save;  // empty: checkpoints unsupported
    std::function<void(const std::string&)> load;
};

namespace {

using SimPtr = std::unique_ptr<cf_sim>;

thread_local std::string lastError;

/// Run `body`, converting any exception into `failure` plus cf_last_error().
template <class R, class Body>
R guarded(R failure, Body&& body) noexcept {
    try {
        return body();
    } catch (const std::exception& e) {
        lastError = e.what();
    } catch (...) {
        lastError = "unknown error";
    }
    return failure;
}

void require(bool ok, const char* message) {
    if (!ok) throw std::invalid_argument(message);
}

void requireOmega(double omega) {
    require(omega > 0.0 && omega < 2.0, "relaxation rate omega must lie in (0, 2)");
}

void requireFinite(std::initializer_list<double> values) {
    for (double v : values) require(std::isfinite(v), "parameters must be finite");
}

void requireExtents(const cf_sim::Dims& dims, int64_t minimum) {
    for (int64_t n : dims)
        require(n >= minimum, minimum > 1 ? "every grid extent must be at least 3"
                                          : "every grid extent must be positive");
}

double sumOver(const cf_sim::Dims& dims, const cf_sim::FieldFn& at) {
    double sum = 0.0;
    for (int64_t x = 0; x < dims[0]; ++x)
        for (int64_t y = 0; y < dims[1]; ++y)
            for (int64_t z = 0; z < dims[2]; ++z) sum += at(x, y, z);
    return sum;
}

// --- Shared pieces the adapters assemble ----------------------------------------

template <class Solver>
SimPtr makeSim(const std::shared_ptr<Solver>& s, cf_sim::Dims dims) {
    auto sim = std::make_unique<cf_sim>();
    sim->dims = dims;
    sim->run = [s](int64_t n) { s->run(n); };
    return sim;
}

/// Velocity components, speed and mean kinetic energy from `velocity(x, y, z)`.
template <class VelocityFn>
void addVelocity(cf_sim& sim, int components, VelocityFn velocity) {
    const auto squared = [velocity](int64_t x, int64_t y, int64_t z) {
        double sum = 0.0;
        for (double c : velocity(x, y, z)) sum += c * c;
        return sum;
    };
    sim.fields.push_back({"speed", [squared](int64_t x, int64_t y, int64_t z) {
                              return std::sqrt(squared(x, y, z));
                          }});
    sim.velocity = [velocity, components](int64_t x, int64_t y, int64_t z) {
        const auto u = velocity(x, y, z);
        std::array<double, 3> out{};
        for (std::size_t a = 0; a < static_cast<std::size_t>(components); ++a) out[a] = u[a];
        return out;
    };
    static constexpr const char* names[] = {"ux", "uy", "uz"};
    for (int a = 0; a < components; ++a)
        sim.fields.push_back({names[a], [velocity, a](int64_t x, int64_t y, int64_t z) {
                                  return velocity(x, y, z)[static_cast<std::size_t>(a)];
                              }});
    sim.diagnostics.push_back({"kinetic energy", [squared, dims = sim.dims] {
                                   const auto cells = static_cast<double>(dims[0] * dims[1] * dims[2]);
                                   return 0.5 * sumOver(dims, squared) / cells;
                               }});
}

void addDensity(cf_sim& sim, cf_sim::FieldFn density) {
    sim.diagnostics.push_back(
        {"total mass", [density, dims = sim.dims] { return sumOver(dims, density); }});
    sim.fields.push_back({"density", std::move(density)});
}

template <class Solver>
void addCheckpoint(cf_sim& sim, const std::shared_ptr<Solver>& s) {
    sim.save = [s](const std::string& path) { cf::io::saveCheckpoint(path, s->lattice()); };
    sim.load = [s](const std::string& path) { cf::io::loadCheckpoint(path, s->lattice()); };
}

/// Density and velocity from raw populations, for solvers that expose only their
/// lattice.
template <class D, class Solver>
double latticeDensity(Solver& s, int64_t cell) {
    double rho = 0.0;
    for (int i = 0; i < D::q; ++i) rho += s.lattice().populations()(i, cell);
    return rho;
}

template <class D, class Solver>
std::array<double, 2> latticeFlux(Solver& s, int64_t cell) {
    std::array<double, 2> j{};
    double rho = 0.0;
    for (int i = 0; i < D::q; ++i) {
        const double f = s.lattice().populations()(i, cell);
        rho += f;
        for (int a = 0; a < 2; ++a) j[static_cast<std::size_t>(a)] += f * D::c[i][a];
    }
    return {j[0] / rho, j[1] / rho};
}

// --- Adapters, one per solver ---------------------------------------------------

template <template <class, class> class Dyn>
SimPtr cavity2d(int64_t nx, int64_t ny, double omega, double lid) {
    using Solver = solver::LidDrivenCavity2D<cf::backend::Default, double,
                                             Dyn<double, cf::descriptors::D2Q9>>;
    auto s = std::make_shared<Solver>(nx, ny, omega, lid);
    auto sim = makeSim(s, {nx, ny, 1});
    addVelocity(*sim, 2, [s](int64_t x, int64_t y, int64_t) { return s->velocity(x, y); });
    addDensity(*sim, [s](int64_t x, int64_t y, int64_t) { return s->density(x, y); });
    sim->profile = {"ux along the vertical centreline", ny,
                    [s, nx](int64_t y) { return s->velocity(nx / 2, y)[0]; }, {}};
    addCheckpoint(*sim, s);
    return sim;
}

SimPtr cavity3d(int64_t nx, int64_t ny, int64_t nz, double omega, double lid) {
    auto s = std::make_shared<solver::LidDrivenCavity3D<>>(nx, ny, nz, omega, lid);
    auto sim = makeSim(s, {nx, ny, nz});
    addVelocity(*sim, 3, [s](int64_t x, int64_t y, int64_t z) { return s->velocity(x, y, z); });
    addDensity(*sim, [s](int64_t x, int64_t y, int64_t z) { return s->density(x, y, z); });
    sim->profile = {"ux along the vertical centreline", nz,
                    [s, nx, ny](int64_t z) { return s->velocity(nx / 2, ny / 2, z)[0]; }, {}};
    addCheckpoint(*sim, s);
    return sim;
}

SimPtr poiseuille2d(int64_t nx, int64_t ny, double omega, double force) {
    auto s = std::make_shared<solver::PoiseuilleChannel2D<>>(nx, ny, omega, force);
    auto sim = makeSim(s, {nx, ny, 1});
    addVelocity(*sim, 2, [s](int64_t x, int64_t y, int64_t) { return s->velocity(x, y); });
    addDensity(*sim, [s, ny](int64_t x, int64_t y, int64_t) {
        return latticeDensity<cf::descriptors::D2Q9>(*s, x * ny + y);
    });
    sim->profile = {"ux across the channel", ny,
                    [s, nx](int64_t y) { return s->velocity(nx / 2, y)[0]; },
                    [s, omega](int64_t y) { return s->analyticUx(y, omega); }};
    addCheckpoint(*sim, s);
    return sim;
}

SimPtr rayleighBenard(int64_t nx, int64_t ny, double ra, double pr, double uf, double amplitude) {
    using Solver = solver::RayleighBenard2D<>;
    auto s = std::make_shared<Solver>(Solver::fromDimensionless(nx, ny, ra, pr, uf));
    s->perturbTemperature(amplitude);
    auto sim = makeSim(s, {nx, ny, 1});
    sim->fields.push_back(
        {"temperature", [s](int64_t x, int64_t y, int64_t) { return s->temperatureAt(x, y); }});
    addVelocity(*sim, 2, [s](int64_t x, int64_t y, int64_t) { return s->velocityAt(x, y); });
    // Nu = 1 + <u_y T> H / (kappa dT), with dT = 1 between the plates.
    const double height = static_cast<double>(ny);
    const double kappa = uf * height / std::sqrt(ra / pr) / pr;
    sim->diagnostics.push_back({"Nusselt number", [s, nx, ny, height, kappa] {
                                    const double flux = sumOver({nx, ny, 1}, [&](auto x, auto y, auto) {
                                        return s->velocityAt(x, y)[1] * s->temperatureAt(x, y);
                                    });
                                    return 1.0 + flux / static_cast<double>(nx * ny) * height / kappa;
                                }});
    sim->profile = {"mean temperature vs height (reference: pure conduction)", ny,
                    [s](int64_t y) { return s->horizontallyAveragedT(y); },
                    [s](int64_t y) { return s->conductionProfile(y); }};
    return sim;
}

/// Density, pressure and phase diagnostics shared by both Shan-Chen initial states.
SimPtr shanChen(const std::shared_ptr<solver::ShanChen2D<>>& s, double g, double rho0) {
    const int64_t nx = s->nx(), ny = s->ny();
    auto sim = makeSim(s, {nx, ny, 1});
    addDensity(*sim, [s](int64_t x, int64_t y, int64_t) { return s->density(x, y); });
    sim->fields.push_back({"pressure", [s, g, rho0](int64_t x, int64_t y, int64_t) {
                               return cf::shanChenPressure(s->density(x, y), g, rho0, 1.0 / 3.0);
                           }});
    sim->diagnostics.push_back({"min density", [s] { return s->minMaxDensity()[0]; }});
    sim->diagnostics.push_back({"max density", [s] { return s->minMaxDensity()[1]; }});
    sim->profile = {"density along the horizontal midline", nx,
                    [s, ny](int64_t x) { return s->density(x, ny / 2); }, {}};
    addCheckpoint(*sim, s);
    return sim;
}

SimPtr shanChenMixture(int64_t nx, int64_t ny, double omega, double g, double mean, double noise) {
    auto s = std::make_shared<solver::MultiComponentShanChen2D<>>(nx, ny, omega, g);
    s->initMixed(mean, noise);
    auto sim = makeSim(s, {nx, ny, 1});
    sim->fields.push_back({"phase (A - B)", [s](int64_t x, int64_t y, int64_t) {
                               const double a = s->densityA(x, y), b = s->densityB(x, y);
                               return (a - b) / (a + b);
                           }});
    sim->fields.push_back(
        {"density A", [s](int64_t x, int64_t y, int64_t) { return s->densityA(x, y); }});
    sim->fields.push_back(
        {"density B", [s](int64_t x, int64_t y, int64_t) { return s->densityB(x, y); }});
    sim->diagnostics.push_back({"segregation", [s] { return s->segregation(); }});
    sim->diagnostics.push_back({"mass A", [s] { return s->totalMass()[0]; }});
    sim->diagnostics.push_back({"mass B", [s] { return s->totalMass()[1]; }});
    sim->profile = {"density A along the horizontal midline", nx,
                    [s, ny](int64_t x) { return s->densityA(x, ny / 2); }, {}};
    return sim;
}

SimPtr porous(int64_t nx, int64_t ny, double omega, double force, double ns) {
    using D = cf::descriptors::PorousD2Q9;
    auto s = std::make_shared<solver::PorousBox2D<>>(nx, ny, omega, force);
    s->setUniformSolidFraction(ns);
    auto sim = makeSim(s, {nx, ny, 1});
    addVelocity(*sim, 2,
                [s, ny](int64_t x, int64_t y, int64_t) { return latticeFlux<D>(*s, x * ny + y); });
    addDensity(*sim, [s, ny](int64_t x, int64_t y, int64_t) {
        return latticeDensity<D>(*s, x * ny + y);
    });
    sim->diagnostics.push_back({"mean flux", [s] { return s->meanFluxVelocityX(); }});
    sim->diagnostics.push_back(
        {"Darcy flux (analytic)", [s, ns] { return s->analyticFluxVelocityX(ns); }});
    sim->profile = {"flux velocity across the box", ny,
                    [s, nx, ny](int64_t y) { return latticeFlux<D>(*s, nx / 2 * ny + y)[0]; },
                    [s, ns](int64_t) { return s->analyticFluxVelocityX(ns); }};
    addCheckpoint(*sim, s);
    return sim;
}

/// Shared by the CPU tunnel and its CUDA and OpenCL mirrors, which have the same API.
template <class Tunnel>
SimPtr windTunnel(const std::shared_ptr<Tunnel>& s) {
    const int64_t nx = s->nx(), ny = s->ny(), nz = s->nz();
    auto sim = makeSim(s, {nx, ny, nz});
    addVelocity(*sim, 3, [s](int64_t x, int64_t y, int64_t z) { return s->velocity(x, y, z); });
    sim->fields.push_back(
        {"solid", [s](int64_t x, int64_t y, int64_t z) { return s->solidFraction(x, y, z); }});
    sim->profile = {"ux along the tunnel axis", nx,
                    [s, ny, nz](int64_t x) { return s->velocity(x, ny / 2, nz / 2)[0]; }, {}};
    if constexpr (requires { s->lattice(); }) addCheckpoint(*sim, s);
    return sim;
}

// --- Backend selection ----------------------------------------------------------

bool backendAvailable(int backend) {
    switch (backend) {
        case CF_BACKEND_CPU:
            return true;
#ifdef CYBERFLUIDS_WITH_CUDA
        case CF_BACKEND_CUDA:
            return solver::WindTunnelCuda::cudaAvailable();
#endif
#ifdef CYBERFLUIDS_WITH_OPENCL
        case CF_BACKEND_OPENCL:
            return solver::WindTunnelOpenCL::openclAvailable();
#endif
        default:
            return false;
    }
}

const char* backendName(int backend) {
    switch (backend) {
        case CF_BACKEND_CPU: return "CPU";
        case CF_BACKEND_CUDA: return "CUDA";
        case CF_BACKEND_OPENCL: return "OpenCL";
        default: return "unknown";
    }
}

/// Build a tunnel on `backend`, let `place` add the obstacle, and wrap it.
template <class Place>
SimPtr windTunnelOn(int backend, const cf_sim::Dims& n, double omega, double inflow, Place place) {
    requireExtents(n, 3);
    requireOmega(omega);
    requireFinite({inflow});
    if (!backendAvailable(backend))
        throw std::runtime_error(std::string("the ") + backendName(backend) +
                                 " backend is not available in this build or on this machine");
    const auto build = [&]<class Tunnel>(std::type_identity<Tunnel>) {
        auto s = std::make_shared<Tunnel>(n[0], n[1], n[2], omega, inflow);
        place(*s);
        return windTunnel(s);
    };
#ifdef CYBERFLUIDS_WITH_CUDA
    if (backend == CF_BACKEND_CUDA) return build(std::type_identity<solver::WindTunnelCuda>{});
#endif
#ifdef CYBERFLUIDS_WITH_OPENCL
    if (backend == CF_BACKEND_OPENCL) return build(std::type_identity<solver::WindTunnelOpenCL>{});
#endif
    return build(std::type_identity<solver::WindTunnel3D<>>{});
}

// --- Slices and VTK -------------------------------------------------------------

void readSlice(const cf_sim& sim, int field, int axis, int64_t index, double* out) {
    require(field >= 0 && field < static_cast<int>(sim.fields.size()), "field index out of range");
    require(axis >= 0 && axis < 3, "axis must be 0, 1 or 2");
    const auto normal = static_cast<std::size_t>(axis);
    require(index >= 0 && index < sim.dims[normal], "slice index out of range");
    require(out != nullptr, "output buffer is NULL");

    const std::size_t a = axis == 0 ? 1 : 0, b = axis == 2 ? 1 : 2;
    const auto& at = sim.fields[static_cast<std::size_t>(field)].at;
    cf_sim::Dims p{};
    p[normal] = index;
    for (p[a] = 0; p[a] < sim.dims[a]; ++p[a])
        for (p[b] = 0; p[b] < sim.dims[b]; ++p[b]) *out++ = at(p[0], p[1], p[2]);
}

void writeVtk(const cf_sim& sim, const std::string& path) {
    cf::io::VtkStructuredWriter<3> writer(sim.dims[0], sim.dims[1], sim.dims[2]);
    using Coord = cf::io::VtkStructuredWriter<3>::Coord;
    for (const auto& f : sim.fields) {
        std::string name = f.name;  // VTK data names cannot contain whitespace
        for (char& c : name)
            if (c == ' ') c = '_';
        writer.addScalar(name, [&f](Coord c) { return f.at(c[0], c[1], c[2]); });
    }
    if (sim.velocity)
        writer.addVector("velocity", [&sim](Coord c) { return sim.velocity(c[0], c[1], c[2]); });
    // The writer does not report I/O errors, so check the destination first.
    require(std::ofstream(path).good(), "cannot open the VTK file for writing");
    writer.write(path);
}

int checkpoint(const std::function<void(const std::string&)>& action, const char* path) {
    if (!action) throw std::runtime_error("this simulation does not support checkpoints");
    require(path != nullptr, "path is NULL");
    action(path);
    return 0;
}

/// Constructor wrapper: NULL plus cf_last_error() on any failure.
template <class Body>
cf_sim* create(Body&& body) {
    return guarded<cf_sim*>(nullptr, [&] { return body().release(); });
}

}  // namespace

extern "C" {

const char* cf_last_error(void) { return lastError.c_str(); }

int cf_backend_available(int backend) {
    return guarded(0, [&] { return backendAvailable(backend) ? 1 : 0; });
}

cf_sim* cf_sim_create_cavity2d(int64_t nx, int64_t ny, double omega, double lid_velocity,
                               int collision) {
    return create([&]() -> SimPtr {
        requireExtents({nx, ny, 1}, 1);
        requireOmega(omega);
        requireFinite({lid_velocity});
        switch (collision) {
            case CF_COLLISION_BGK:
                return cavity2d<cf::BGKdynamics>(nx, ny, omega, lid_velocity);
            case CF_COLLISION_TRT:
                return cavity2d<cf::TRTdynamics>(nx, ny, omega, lid_velocity);
            case CF_COLLISION_MRT:
                return cavity2d<cf::MRTdynamics>(nx, ny, omega, lid_velocity);
            case CF_COLLISION_REGULARIZED:
                return cavity2d<cf::RegularizedBGKdynamics>(nx, ny, omega, lid_velocity);
            default:
                throw std::invalid_argument("unknown collision model");
        }
    });
}

cf_sim* cf_sim_create_cavity3d(int64_t nx, int64_t ny, int64_t nz, double omega,
                               double lid_velocity) {
    return create([&] {
        requireExtents({nx, ny, nz}, 1);
        requireOmega(omega);
        requireFinite({lid_velocity});
        return cavity3d(nx, ny, nz, omega, lid_velocity);
    });
}

cf_sim* cf_sim_create_poiseuille2d(int64_t nx, int64_t ny, double omega, double force_x) {
    return create([&] {
        requireExtents({nx, ny, 1}, 1);
        requireOmega(omega);
        requireFinite({force_x});
        return poiseuille2d(nx, ny, omega, force_x);
    });
}

cf_sim* cf_sim_create_rayleigh_benard(int64_t nx, int64_t ny, double rayleigh, double prandtl,
                                      double free_fall_velocity, double perturbation) {
    return create([&] {
        requireExtents({nx, ny, 1}, 1);
        requireFinite({rayleigh, prandtl, free_fall_velocity, perturbation});
        require(rayleigh > 0.0 && prandtl > 0.0 && free_fall_velocity > 0.0,
                "Rayleigh number, Prandtl number and free-fall velocity must be positive");
        return rayleighBenard(nx, ny, rayleigh, prandtl, free_fall_velocity, perturbation);
    });
}

cf_sim* cf_sim_create_shan_chen(int64_t nx, int64_t ny, double omega, double g, double rho0,
                                double noise) {
    return create([&] {
        requireExtents({nx, ny, 1}, 1);
        requireOmega(omega);
        requireFinite({g, rho0, noise});
        require(rho0 > 0.0, "reference density must be positive");
        auto s = std::make_shared<solver::ShanChen2D<>>(nx, ny, omega,
                                                        cf::ShanChenParameters<double>{g, rho0});
        s->initDensity(rho0, noise);
        return shanChen(s, g, rho0);
    });
}

cf_sim* cf_sim_create_shan_chen_droplet(int64_t nx, int64_t ny, double omega, double g,
                                        double rho_liquid, double rho_vapour, double radius) {
    return create([&] {
        requireExtents({nx, ny, 1}, 1);
        requireOmega(omega);
        requireFinite({g, rho_liquid, rho_vapour, radius});
        require(rho_liquid > 0.0 && rho_vapour > 0.0, "densities must be positive");
        constexpr double rho0 = 1.0;
        auto s = std::make_shared<solver::ShanChen2D<>>(nx, ny, omega,
                                                        cf::ShanChenParameters<double>{g, rho0});
        s->initDroplet(rho_liquid, rho_vapour, radius);
        return shanChen(s, g, rho0);
    });
}

cf_sim* cf_sim_create_shan_chen_mixture(int64_t nx, int64_t ny, double omega, double g,
                                        double mean_density, double noise) {
    return create([&] {
        requireExtents({nx, ny, 1}, 1);
        requireOmega(omega);
        requireFinite({g, mean_density, noise});
        require(mean_density > 0.0, "mean density must be positive");
        return shanChenMixture(nx, ny, omega, g, mean_density, noise);
    });
}

cf_sim* cf_sim_create_porous(int64_t nx, int64_t ny, double omega, double force_x,
                             double solid_fraction) {
    return create([&] {
        requireExtents({nx, ny, 1}, 1);
        requireOmega(omega);
        requireFinite({force_x});
        require(solid_fraction > 0.0 && solid_fraction <= 1.0,
                "solid fraction must lie in (0, 1]");
        return porous(nx, ny, omega, force_x, solid_fraction);
    });
}

cf_sim* cf_sim_create_wind_tunnel(int64_t nx, int64_t ny, int64_t nz, double omega, double inflow,
                                  double cx, double cy, double cz, double radius, int backend) {
    return create([&] {
        requireFinite({cx, cy, cz, radius});
        return windTunnelOn(backend, {nx, ny, nz}, omega, inflow,
                            [&](auto& tunnel) { tunnel.setObstacleSphere(cx, cy, cz, radius); });
    });
}

cf_sim* cf_sim_create_wind_tunnel_stl(const char* path, int resolution, int pad_up, int pad_down,
                                      int pad_lat, double omega, double inflow, int backend) {
    return create([&]() -> SimPtr {
        require(path != nullptr, "path is NULL");
        require(resolution >= 1, "resolution must be positive");
        require(pad_up >= 0 && pad_down >= 0 && pad_lat >= 0, "padding must not be negative");
#ifdef CYBERFLUIDS_WITH_GEOMETRY
        const auto obj = cf::geometry::loadAndVoxelize(path, resolution, 1);
        const cf_sim::Dims n{pad_up + obj.nx + pad_down, obj.ny + 2 * pad_lat,
                             obj.nz + 2 * pad_lat};
        return windTunnelOn(backend, n, omega, inflow, [&](auto& tunnel) {
            tunnel.setObstacleField(obj, pad_up, pad_lat, pad_lat);
        });
#else
        throw std::runtime_error(
            "STL import needs a library built with -DCYBERFLUIDS_GEOMETRY=ON");
#endif
    });
}

void cf_sim_destroy(cf_sim* sim) { delete sim; }

int cf_sim_run(cf_sim* sim, int64_t steps) {
    return guarded(-1, [&] {
        require(steps >= 0, "steps must not be negative");
        sim->run(steps);
        sim->steps += steps;
        return 0;
    });
}

int64_t cf_sim_steps(const cf_sim* sim) { return sim->steps; }

void cf_sim_dims(const cf_sim* sim, int64_t out_dims[3]) {
    for (std::size_t a = 0; a < 3; ++a) out_dims[a] = sim->dims[a];
}

int cf_sim_field_count(const cf_sim* sim) { return static_cast<int>(sim->fields.size()); }

const char* cf_sim_field_name(const cf_sim* sim, int field) {
    if (field < 0 || field >= cf_sim_field_count(sim)) return nullptr;
    return sim->fields[static_cast<std::size_t>(field)].name.c_str();
}

int cf_sim_read_slice(cf_sim* sim, int field, int axis, int64_t index, double* out) {
    return guarded(-1, [&] {
        readSlice(*sim, field, axis, index, out);
        return 0;
    });
}

int cf_sim_diagnostic_count(const cf_sim* sim) {
    return static_cast<int>(sim->diagnostics.size());
}

const char* cf_sim_diagnostic_name(const cf_sim* sim, int diagnostic) {
    if (diagnostic < 0 || diagnostic >= cf_sim_diagnostic_count(sim)) return nullptr;
    return sim->diagnostics[static_cast<std::size_t>(diagnostic)].name.c_str();
}

double cf_sim_diagnostic(cf_sim* sim, int diagnostic) {
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    if (diagnostic < 0 || diagnostic >= cf_sim_diagnostic_count(sim)) return nan;
    return guarded(nan,
                   [&] { return sim->diagnostics[static_cast<std::size_t>(diagnostic)].value(); });
}

const char* cf_sim_profile_name(const cf_sim* sim) { return sim->profile.name.c_str(); }
int64_t cf_sim_profile_length(const cf_sim* sim) { return sim->profile.length; }
int cf_sim_profile_has_reference(const cf_sim* sim) { return sim->profile.reference ? 1 : 0; }

int cf_sim_read_profile(cf_sim* sim, double* out_values, double* out_reference) {
    return guarded(-1, [&] {
        require(out_values != nullptr, "output buffer is NULL");
        const auto& p = sim->profile;
        for (int64_t i = 0; i < p.length; ++i) out_values[i] = p.value(i);
        if (out_reference && p.reference)
            for (int64_t i = 0; i < p.length; ++i) out_reference[i] = p.reference(i);
        return 0;
    });
}

int cf_sim_write_vtk(cf_sim* sim, const char* path) {
    return guarded(-1, [&] {
        require(path != nullptr, "path is NULL");
        writeVtk(*sim, path);
        return 0;
    });
}

int cf_sim_checkpoint_supported(const cf_sim* sim) { return sim->save ? 1 : 0; }

int cf_sim_save_checkpoint(cf_sim* sim, const char* path) {
    return guarded(-1, [&] { return checkpoint(sim->save, path); });
}

int cf_sim_load_checkpoint(cf_sim* sim, const char* path) {
    return guarded(-1, [&] { return checkpoint(sim->load, path); });
}

}  // extern "C"
