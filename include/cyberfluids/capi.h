/* Cyberfluids C ABI — a thin, stable C surface over the C++20 core, wrapped by
 * the Python (ctypes + NumPy) and Swift (SwiftPM) bindings. See
 * openspec/specs/language-bindings/spec.md.
 *
 * Two layers: `cf_sim_*` drives every solver through one self-describing handle
 * (used by the Rust binding and the studio); `cf_cavity2d_*` and
 * `cf_wind_tunnel_*` are the solver-specific functions used by Python and Swift.
 */
#ifndef CYBERFLUIDS_CAPI_H
#define CYBERFLUIDS_CAPI_H

#include <stdint.h>

#include "cyberfluids/interop/dlpack.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Library version string, e.g. "0.0.1". */
const char *cf_version(void);

/* Opaque handle to a 2D lid-driven cavity (D2Q9, BGK). */
typedef struct cf_cavity2d cf_cavity2d;

/* Create a cavity on an nx*ny grid with relaxation omega and lid velocity.
 * Returns NULL on invalid arguments (nx<=0 || ny<=0). */
cf_cavity2d *cf_cavity2d_create(int64_t nx, int64_t ny, double omega, double lid_velocity);

/* Release a cavity created by cf_cavity2d_create. Safe on NULL. */
void cf_cavity2d_destroy(cf_cavity2d *handle);

/* Advance the simulation by `steps` collide-and-stream iterations. */
void cf_cavity2d_run(cf_cavity2d *handle, int64_t steps);

/* Advance the simulation by a single iteration. */
void cf_cavity2d_step(cf_cavity2d *handle);

int64_t cf_cavity2d_nx(const cf_cavity2d *handle);
int64_t cf_cavity2d_ny(const cf_cavity2d *handle);

/* Write the velocity field into out_u (length nx*ny*2, C order:
 * out_u[(x*ny + y)*2 + component]). */
void cf_cavity2d_velocity(cf_cavity2d *handle, double *out_u);

/* Write the density field into out_rho (length nx*ny, C order:
 * out_rho[x*ny + y]). */
void cf_cavity2d_density(cf_cavity2d *handle, double *out_rho);

/* Zero-copy DLPack export. Each returns a heap DLManagedTensor aliasing a live
 * NumPP buffer (no copy). The caller owns the pointer and MUST call its deleter
 * exactly once; a DLPack consumer (numpy/torch from_dlpack) does this when the
 * imported view is released. Returns NULL on a NULL handle.
 *
 * populations: shape {9, nx*ny} float64 — aliases the live populations buffer.
 *   NOTE: step() swaps the populations buffer, so a tensor exported here becomes
 *   stale after the next step; export it after the final step, or re-export.
 * velocity/density: refresh the in-place macroscopic cache, then alias it. These
 *   caches are stable across steps (re-call after stepping to see fresh values). */
DLManagedTensor *cf_cavity2d_populations_dlpack(cf_cavity2d *handle);
DLManagedTensor *cf_cavity2d_velocity_dlpack(cf_cavity2d *handle);
DLManagedTensor *cf_cavity2d_density_dlpack(cf_cavity2d *handle);

/* ---- 3D wind tunnel: external flow past an obstacle (D3Q19) ---- */

/* Opaque handle to a 3D wind tunnel. */
typedef struct cf_wind_tunnel cf_wind_tunnel;

/* Create an empty tunnel of the given grid with relaxation omega and free-stream
 * inflow speed (lattice units). Add an obstacle with cf_wind_tunnel_set_sphere or
 * cf_wind_tunnel_create_from_stl. Returns NULL on invalid dimensions. */
cf_wind_tunnel *cf_wind_tunnel_create(int64_t nx, int64_t ny, int64_t nz, double omega,
                                      double inflow);

/* Load an STL/OBJ, size a tunnel around it (pads in cells: upstream, downstream,
 * lateral), and embed the voxelized obstacle. `resolution` = obstacle cells along
 * its longest axis. Returns NULL when the build lacks STL support (see
 * cf_geometry_available) or on read failure. */
cf_wind_tunnel *cf_wind_tunnel_create_from_stl(const char *path, int resolution, int pad_up,
                                               int pad_down, int pad_lat, double omega,
                                               double inflow);

/* Set a solid sphere obstacle (centre and radius in lattice cells). */
void cf_wind_tunnel_set_sphere(cf_wind_tunnel *handle, double cx, double cy, double cz,
                               double radius);

void cf_wind_tunnel_run(cf_wind_tunnel *handle, int64_t steps);
void cf_wind_tunnel_destroy(cf_wind_tunnel *handle);

int64_t cf_wind_tunnel_nx(const cf_wind_tunnel *handle);
int64_t cf_wind_tunnel_ny(const cf_wind_tunnel *handle);
int64_t cf_wind_tunnel_nz(const cf_wind_tunnel *handle);

/* Velocity field into out_u (length nx*ny*nz*3, C order
 * out_u[((x*ny+y)*nz+z)*3 + component]). */
void cf_wind_tunnel_velocity(cf_wind_tunnel *handle, double *out_u);
/* Solid fraction into out_ns (length nx*ny*nz, same cell order). */
void cf_wind_tunnel_solid(cf_wind_tunnel *handle, double *out_ns);
/* Write a legacy-VTK STRUCTURED_POINTS file (velocity, speed, solid) for ParaView. */
void cf_wind_tunnel_write_vtk(cf_wind_tunnel *handle, const char *path);

/* 1 if the library was built with STL geometry support, else 0. */
int cf_geometry_available(void);

/* ---- Uniform simulation interface over every solver ----
 *
 * One constructor per scenario, then one shared surface to advance the
 * simulation and read whatever fields and diagnostics it offers. All quantities
 * are in lattice units; relaxation rates must lie in the open interval (0, 2).
 *
 * Constructors return NULL and int-returning calls return -1 on failure, with a
 * message available from cf_last_error(). A handle may move between threads but
 * must not be used from two threads at once. */

typedef struct cf_sim cf_sim;

typedef enum cf_collision {
    CF_COLLISION_BGK = 0,
    CF_COLLISION_TRT = 1,
    CF_COLLISION_MRT = 2,
    CF_COLLISION_REGULARIZED = 3
} cf_collision;

typedef enum cf_backend {
    CF_BACKEND_CPU = 0,
    CF_BACKEND_CUDA = 1,
    CF_BACKEND_OPENCL = 2
} cf_backend;

/* Message for the last failed cf_sim_* call on this thread ("" if none). The
 * pointer stays valid until the next failure on the same thread. */
const char *cf_last_error(void);

/* 1 if wind tunnels can run on `backend` (a cf_backend): compiled into this
 * library and, for GPU backends, a usable device is present. */
int cf_backend_available(int backend);

/* 2D lid-driven cavity (D2Q9); `collision` is a cf_collision. */
cf_sim *cf_sim_create_cavity2d(int64_t nx, int64_t ny, double omega, double lid_velocity,
                               int collision);

/* 3D lid-driven cavity (D3Q19, BGK); the lid is the top z face, moving in +x. */
cf_sim *cf_sim_create_cavity3d(int64_t nx, int64_t ny, int64_t nz, double omega,
                               double lid_velocity);

/* Plane channel flow driven by a body force; walls at the y extremes. */
cf_sim *cf_sim_create_poiseuille2d(int64_t nx, int64_t ny, double omega, double force_x);

/* Rayleigh-Benard convection from dimensionless parameters. `perturbation` seeds
 * the temperature field so that convection can start. */
cf_sim *cf_sim_create_rayleigh_benard(int64_t nx, int64_t ny, double rayleigh, double prandtl,
                                      double free_fall_velocity, double perturbation);

/* Single-component Shan-Chen fluid from a near-uniform density (`g` < 0 attracts). */
cf_sim *cf_sim_create_shan_chen(int64_t nx, int64_t ny, double omega, double g, double rho0,
                                double noise);

/* Single-component Shan-Chen fluid from a centred liquid droplet (rho0 = 1). */
cf_sim *cf_sim_create_shan_chen_droplet(int64_t nx, int64_t ny, double omega, double g,
                                        double rho_liquid, double rho_vapour, double radius);

/* Two immiscible Shan-Chen components from a mixed state (`g` > 0 repels). */
cf_sim *cf_sim_create_shan_chen_mixture(int64_t nx, int64_t ny, double omega, double g,
                                        double mean_density, double noise);

/* Force-driven flow through a uniform porous medium of solid fraction (0, 1]. */
cf_sim *cf_sim_create_porous(int64_t nx, int64_t ny, double omega, double force_x,
                             double solid_fraction);

/* 3D wind tunnel past a sphere (D3Q19) on `backend` (a cf_backend). */
cf_sim *cf_sim_create_wind_tunnel(int64_t nx, int64_t ny, int64_t nz, double omega, double inflow,
                                  double cx, double cy, double cz, double radius, int backend);

/* 3D wind tunnel past a voxelized STL/OBJ; arguments as
 * cf_wind_tunnel_create_from_stl. Needs cf_geometry_available(). */
cf_sim *cf_sim_create_wind_tunnel_stl(const char *path, int resolution, int pad_up, int pad_down,
                                      int pad_lat, double omega, double inflow, int backend);

/* Release a simulation. Safe on NULL. */
void cf_sim_destroy(cf_sim *sim);

/* Advance by `steps` (>= 0) iterations. */
int cf_sim_run(cf_sim *sim, int64_t steps);

/* Iterations advanced since creation. */
int64_t cf_sim_steps(const cf_sim *sim);

/* Grid extents {nx, ny, nz}; nz == 1 for 2D simulations. */
void cf_sim_dims(const cf_sim *sim, int64_t out_dims[3]);

/* Scalar fields by index; the name is NULL when `field` is out of range. Velocity
 * components are always named "ux", "uy" and "uz". */
int cf_sim_field_count(const cf_sim *sim);
const char *cf_sim_field_name(const cf_sim *sim, int field);

/* Read the plane where coordinate `axis` (0 = x, 1 = y, 2 = z) equals `index`.
 * With (a, b) the two remaining axes in increasing order, out[i*n_b + j] is the
 * value at a = i, b = j. For a 2D simulation use axis 2, index 0. */
int cf_sim_read_slice(cf_sim *sim, int field, int axis, int64_t index, double *out);

/* Scalar diagnostics by index (mass, kinetic energy, analytic targets, ...). An
 * out-of-range value is NaN. */
int cf_sim_diagnostic_count(const cf_sim *sim);
const char *cf_sim_diagnostic_name(const cf_sim *sim, int diagnostic);
double cf_sim_diagnostic(cf_sim *sim, int diagnostic);

/* A characteristic 1D profile. `out_reference` receives the analytic solution and
 * is untouched when there is none; it may be NULL. Both buffers hold
 * cf_sim_profile_length() values. */
const char *cf_sim_profile_name(const cf_sim *sim);
int64_t cf_sim_profile_length(const cf_sim *sim);
int cf_sim_profile_has_reference(const cf_sim *sim);
int cf_sim_read_profile(cf_sim *sim, double *out_values, double *out_reference);

/* Write every field, plus a "velocity" vector where the solver has one, to a
 * legacy-VTK STRUCTURED_POINTS file. */
int cf_sim_write_vtk(cf_sim *sim, const char *path);

/* Checkpoint the populations to a NumPy .npy, or restore them into a simulation
 * created with the same parameters. The file holds populations only, so the step
 * counter is not restored. Unsupported simulations fail with an error. */
int cf_sim_checkpoint_supported(const cf_sim *sim);
int cf_sim_save_checkpoint(cf_sim *sim, const char *path);
int cf_sim_load_checkpoint(cf_sim *sim, const char *path);

/* ---- 3D wave tank with a floating body ----
 *
 * SI units throughout. x runs along the waves and is 0 in the middle of the tank, y is
 * 0 in the middle, z is the height above the bed. Set waves, zones and the body first,
 * then run. Calls that return int give 0 on success and -1 on failure, with a message
 * from cf_last_error(). */
typedef struct cf_wave_tank cf_wave_tank;

typedef struct cf_wave_tank_config {
    double size[3];         /* length, width, height; width of the half if symmetry_y */
    double depth;           /* of still water */
    double dx, dt;          /* cell size and time step */
    double density;         /* of water */
    double gravity;
    double viscosity;       /* kinematic */
    double smagorinsky;     /* turbulence model constant; 0 switches it off */
    double viscosity_floor; /* lowest viscosity, in lattice units */
    int symmetry_y;         /* 1: simulate only the half y > 0 */
} cf_wave_tank_config;

/* Fill in defaults for water. The caller still sets size, depth, dx and dt. */
void cf_wave_tank_config_init(cf_wave_tank_config *config);
cf_wave_tank *cf_wave_tank_create(const cf_wave_tank_config *config);
void cf_wave_tank_destroy(cf_wave_tank *tank);

typedef struct cf_wave {
    double height, period;
    double phase; /* 0 puts a crest at x = 0 when t = 0 */
    double ramp;  /* time over which the wave grows */
} cf_wave;

/* A regular wave of Stokes order 1 or 2. `developed` = 1 starts with the wave already in
 * the whole tank. */
int cf_wave_tank_set_wave(cf_wave_tank *tank, const cf_wave *wave, int order, int developed);
/* An irregular sea: the sum of `count` linear waves. */
int cf_wave_tank_set_irregular_waves(cf_wave_tank *tank, const cf_wave *waves, int count,
                                     int developed);
/* Lengths of the bands that make and absorb waves, and their pull per second. */
int cf_wave_tank_set_zones(cf_wave_tank *tank, double ends, double side, double rate);

/* Motions a body is free to make; combine with |. */
enum {
    CF_FREE_X = 1,
    CF_FREE_Y = 2,
    CF_FREE_Z = 4,
    CF_FREE_ROTATION_X = 8,
    CF_FREE_ROTATION_Y = 16,
    CF_FREE_ROTATION_Z = 32
};
typedef struct cf_body {
    double mass;
    double inertia[3];  /* principal moments about the body's axes */
    double position[3]; /* of the centre of mass */
    int free;           /* CF_FREE_* */
} cf_body;

/* A body of revolution about the vertical axis. `profile` holds `count` pairs (radius,
 * height above the centre of mass), from one end to the other. */
int cf_wave_tank_add_body_profile(cf_wave_tank *tank, const double *profile, int count,
                                  const cf_body *body);
/* A body from a mesh file in metres, with its centre of mass at the origin. Needs a build
 * with geometry support (see cf_geometry_available). */
int cf_wave_tank_add_body_mesh(cf_wave_tank *tank, const char *path, const cf_body *body);

typedef struct cf_body_state {
    double position[3];
    double orientation[4]; /* unit quaternion w, x, y, z */
    double velocity[3];
    double angular_velocity[3];
    double force[3];  /* of the water in the last step, including buoyancy */
    double torque[3]; /* about the centre of mass */
} cf_body_state;
int cf_wave_tank_body_state(const cf_wave_tank *tank, cf_body_state *out);

/* Called once per step from the thread that runs the tank. Write the force and torque on
 * the body besides water and weight; both are zero on entry. */
typedef void (*cf_external_force)(double time, const cf_body_state *state, double force[3],
                                  double torque[3], void *user);
int cf_wave_tank_set_external_force(cf_wave_tank *tank, cf_external_force force, void *user);

int cf_wave_tank_run(cf_wave_tank *tank, int64_t steps);
double cf_wave_tank_time(const cf_wave_tank *tank);
void cf_wave_tank_dims(const cf_wave_tank *tank, int64_t out_dims[3]);
/* Height of the water above the bed: nx * ny values, out[x * ny + y]. */
int cf_wave_tank_surface_height(cf_wave_tank *tank, double *out);
/* Mass of water in the simulated part, or NaN on failure. */
double cf_wave_tank_water_mass(cf_wave_tank *tank);
/* A hint if the settings may give poor results, else "". Valid until the next call. */
const char *cf_wave_tank_warning(cf_wave_tank *tank);

/* Write fill level, pressure, velocity and body as VTK, every `stride` cells between the
 * corners `low` and `high`. Either corner may be NULL, for the edge of the tank. */
int cf_wave_tank_write_vtk(cf_wave_tank *tank, const char *path, const double *low,
                           const double *high, int stride);
/* Save the whole state to a NumPy .npz, or continue from one in a tank set up the same
 * way. The run then continues bit for bit. */
int cf_wave_tank_save_checkpoint(cf_wave_tank *tank, const char *path);
int cf_wave_tank_load_checkpoint(cf_wave_tank *tank, const char *path);

#ifdef __cplusplus
}
#endif

#endif /* CYBERFLUIDS_CAPI_H */
