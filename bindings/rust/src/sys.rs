//! Raw declarations for the `cf_sim_*` part of `include/cyberfluids/capi.h`.

use std::ffi::{c_char, c_double, c_int};

/// Opaque simulation handle.
#[repr(C)]
pub struct CfSim {
    _private: [u8; 0],
}

unsafe extern "C" {
    pub fn cf_version() -> *const c_char;
    pub fn cf_last_error() -> *const c_char;
    pub fn cf_geometry_available() -> c_int;
    pub fn cf_backend_available(backend: c_int) -> c_int;

    pub fn cf_sim_create_cavity2d(
        nx: i64,
        ny: i64,
        omega: c_double,
        lid_velocity: c_double,
        collision: c_int,
    ) -> *mut CfSim;
    pub fn cf_sim_create_cavity3d(
        nx: i64,
        ny: i64,
        nz: i64,
        omega: c_double,
        lid_velocity: c_double,
    ) -> *mut CfSim;
    pub fn cf_sim_create_poiseuille2d(
        nx: i64,
        ny: i64,
        omega: c_double,
        force_x: c_double,
    ) -> *mut CfSim;
    pub fn cf_sim_create_rayleigh_benard(
        nx: i64,
        ny: i64,
        rayleigh: c_double,
        prandtl: c_double,
        free_fall_velocity: c_double,
        perturbation: c_double,
    ) -> *mut CfSim;
    pub fn cf_sim_create_shan_chen(
        nx: i64,
        ny: i64,
        omega: c_double,
        g: c_double,
        rho0: c_double,
        noise: c_double,
    ) -> *mut CfSim;
    pub fn cf_sim_create_shan_chen_droplet(
        nx: i64,
        ny: i64,
        omega: c_double,
        g: c_double,
        rho_liquid: c_double,
        rho_vapour: c_double,
        radius: c_double,
    ) -> *mut CfSim;
    pub fn cf_sim_create_shan_chen_mixture(
        nx: i64,
        ny: i64,
        omega: c_double,
        g: c_double,
        mean_density: c_double,
        noise: c_double,
    ) -> *mut CfSim;
    pub fn cf_sim_create_porous(
        nx: i64,
        ny: i64,
        omega: c_double,
        force_x: c_double,
        solid_fraction: c_double,
    ) -> *mut CfSim;
    pub fn cf_sim_create_wind_tunnel(
        nx: i64,
        ny: i64,
        nz: i64,
        omega: c_double,
        inflow: c_double,
        cx: c_double,
        cy: c_double,
        cz: c_double,
        radius: c_double,
        backend: c_int,
    ) -> *mut CfSim;
    pub fn cf_sim_create_wind_tunnel_stl(
        path: *const c_char,
        resolution: c_int,
        pad_up: c_int,
        pad_down: c_int,
        pad_lat: c_int,
        omega: c_double,
        inflow: c_double,
        backend: c_int,
    ) -> *mut CfSim;

    pub fn cf_sim_destroy(sim: *mut CfSim);
    pub fn cf_sim_run(sim: *mut CfSim, steps: i64) -> c_int;
    pub fn cf_sim_steps(sim: *const CfSim) -> i64;
    pub fn cf_sim_dims(sim: *const CfSim, out_dims: *mut i64);
    pub fn cf_sim_field_count(sim: *const CfSim) -> c_int;
    pub fn cf_sim_field_name(sim: *const CfSim, field: c_int) -> *const c_char;
    pub fn cf_sim_read_slice(
        sim: *mut CfSim,
        field: c_int,
        axis: c_int,
        index: i64,
        out: *mut c_double,
    ) -> c_int;
    pub fn cf_sim_diagnostic_count(sim: *const CfSim) -> c_int;
    pub fn cf_sim_diagnostic_name(sim: *const CfSim, diagnostic: c_int) -> *const c_char;
    pub fn cf_sim_diagnostic(sim: *mut CfSim, diagnostic: c_int) -> c_double;
    pub fn cf_sim_profile_name(sim: *const CfSim) -> *const c_char;
    pub fn cf_sim_profile_length(sim: *const CfSim) -> i64;
    pub fn cf_sim_profile_has_reference(sim: *const CfSim) -> c_int;
    pub fn cf_sim_read_profile(
        sim: *mut CfSim,
        out_values: *mut c_double,
        out_reference: *mut c_double,
    ) -> c_int;
    pub fn cf_sim_write_vtk(sim: *mut CfSim, path: *const c_char) -> c_int;
    pub fn cf_sim_checkpoint_supported(sim: *const CfSim) -> c_int;
    pub fn cf_sim_save_checkpoint(sim: *mut CfSim, path: *const c_char) -> c_int;
    pub fn cf_sim_load_checkpoint(sim: *mut CfSim, path: *const c_char) -> c_int;
}
