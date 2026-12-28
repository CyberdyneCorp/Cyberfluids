//! Safe Rust binding for [Cyberfluids](https://github.com/CyberdyneCorp/Cyberfluids),
//! a C++20 Lattice Boltzmann engine.
//!
//! A [`Setup`] describes a scenario; [`Simulation::new`] builds it. Every simulation
//! then offers the same interface: advance it, and read whatever fields and
//! diagnostics it has. All quantities are in lattice units.
//!
//! ```no_run
//! use cyberfluids::{Axis, Collision, Setup, Simulation};
//!
//! # fn main() -> Result<(), cyberfluids::Error> {
//! let mut cavity = Simulation::new(&Setup::Cavity2D {
//!     nx: 128, ny: 128, omega: 1.0 / 0.6, lid_velocity: 0.05, collision: Collision::Bgk,
//! })?;
//! cavity.run(10_000)?;
//! let speed = cavity.slice("speed", Axis::Z, 0)?;
//! println!("speed at the centre: {}", speed.at(64, 64));
//! # Ok(())
//! # }
//! ```

#![warn(clippy::all)]

mod sys;

use std::ffi::{CStr, CString, c_char, c_int};
use std::fmt;
use std::path::{Path, PathBuf};
use std::ptr::NonNull;

/// An error reported by the engine.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Error(String);

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(&self.0)
    }
}

impl std::error::Error for Error {}

/// Result of a fallible engine call.
pub type Result<T> = std::result::Result<T, Error>;

/// Collision model of the 2D cavity.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Collision {
    /// Single relaxation time.
    Bgk = 0,
    /// Two relaxation times.
    Trt = 1,
    /// Multiple relaxation times.
    Mrt = 2,
    /// BGK with regularized non-equilibrium populations.
    Regularized = 3,
}

/// Where a wind tunnel runs.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Backend {
    /// Host CPU, double precision.
    Cpu = 0,
    /// NVIDIA GPU through CUDA, single precision.
    Cuda = 1,
    /// Any GPU through OpenCL, single precision.
    OpenCl = 2,
}

impl Backend {
    /// Whether the loaded library was built with this backend and a device is present.
    pub fn is_available(self) -> bool {
        // SAFETY: takes a plain integer and has no preconditions.
        unsafe { sys::cf_backend_available(self as c_int) == 1 }
    }
}

/// A coordinate axis.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Axis {
    /// The x axis.
    X = 0,
    /// The y axis.
    Y = 1,
    /// The z axis. Slice 2D simulations along this one, at index 0.
    Z = 2,
}

/// The obstacle in a wind tunnel, and the grid around it.
#[derive(Debug, Clone, PartialEq)]
pub enum Obstacle {
    /// An analytic sphere in a tunnel of the given extents.
    Sphere {
        /// Tunnel extents.
        dims: [i64; 3],
        /// Centre, in cells.
        center: [f64; 3],
        /// Radius, in cells.
        radius: f64,
    },
    /// A voxelized STL/OBJ mesh; the tunnel is sized around it. Needs
    /// [`geometry_available`].
    Mesh {
        /// Mesh file.
        path: PathBuf,
        /// Cells along the longest axis of the mesh.
        resolution: i32,
        /// Padding in cells: upstream, downstream and lateral.
        padding: [i32; 3],
    },
}

/// A scenario and its parameters. `omega` is a relaxation rate in (0, 2).
#[derive(Debug, Clone, PartialEq)]
#[allow(missing_docs)] // field names match the C header, which documents them
pub enum Setup {
    /// 2D lid-driven cavity.
    Cavity2D { nx: i64, ny: i64, omega: f64, lid_velocity: f64, collision: Collision },
    /// 3D lid-driven cavity.
    Cavity3D { nx: i64, ny: i64, nz: i64, omega: f64, lid_velocity: f64 },
    /// Channel flow driven by a body force.
    Poiseuille { nx: i64, ny: i64, omega: f64, force: f64 },
    /// Thermal convection between a hot floor and a cold ceiling.
    RayleighBenard {
        nx: i64,
        ny: i64,
        rayleigh: f64,
        prandtl: f64,
        free_fall_velocity: f64,
        perturbation: f64,
    },
    /// Single-component liquid/vapour separation from a near-uniform density.
    ShanChen { nx: i64, ny: i64, omega: f64, g: f64, rho0: f64, noise: f64 },
    /// A liquid droplet in its vapour.
    Droplet { nx: i64, ny: i64, omega: f64, g: f64, rho_liquid: f64, rho_vapour: f64, radius: f64 },
    /// Two immiscible fluids separating from a mixed state.
    Mixture { nx: i64, ny: i64, omega: f64, g: f64, mean_density: f64, noise: f64 },
    /// Flow through a uniform porous medium.
    Porous { nx: i64, ny: i64, omega: f64, force: f64, solid_fraction: f64 },
    /// External flow past an obstacle.
    WindTunnel { omega: f64, inflow: f64, obstacle: Obstacle, backend: Backend },
}

/// One plane of a scalar field. With (a, b) the in-plane axes in increasing order,
/// values are stored with `b` varying fastest.
#[derive(Debug, Clone, PartialEq)]
pub struct Slice {
    /// Extent along the first in-plane axis.
    pub na: usize,
    /// Extent along the second in-plane axis.
    pub nb: usize,
    /// `na * nb` values.
    pub values: Vec<f64>,
}

impl Slice {
    /// Value at in-plane coordinates (`a`, `b`).
    ///
    /// # Panics
    /// If the coordinates are out of range.
    pub fn at(&self, a: usize, b: usize) -> f64 {
        assert!(a < self.na && b < self.nb, "slice coordinates out of range");
        self.values[a * self.nb + b]
    }
}

/// The characteristic profile of a simulation.
#[derive(Debug, Clone, PartialEq)]
pub struct Profile {
    /// What the profile shows.
    pub name: String,
    /// Computed values.
    pub values: Vec<f64>,
    /// Analytic solution at the same points, if there is one.
    pub reference: Option<Vec<f64>>,
}

/// A running simulation. The underlying C++ solver is released on drop.
pub struct Simulation {
    handle: NonNull<sys::CfSim>,
    dims: [usize; 3],
    fields: Vec<String>,
    diagnostics: Vec<String>,
}

// SAFETY: the solver has no thread affinity, and the C ABI allows moving a handle
// between threads as long as it is not used concurrently; `Simulation` is not `Sync`.
unsafe impl Send for Simulation {}

impl Simulation {
    /// Build a simulation.
    pub fn new(setup: &Setup) -> Result<Self> {
        let handle = NonNull::new(create(setup)?).ok_or_else(last_error)?;
        let mut dims = [0i64; 3];
        // SAFETY: `handle` is live, `dims` has room for three values, and each name
        // index is below the count reported for it.
        unsafe {
            let h = handle.as_ptr();
            sys::cf_sim_dims(h, dims.as_mut_ptr());
            Ok(Self {
                handle,
                dims: dims.map(|n| n as usize),
                fields: (0..sys::cf_sim_field_count(h))
                    .map(|i| text(sys::cf_sim_field_name(h, i)))
                    .collect(),
                diagnostics: (0..sys::cf_sim_diagnostic_count(h))
                    .map(|i| text(sys::cf_sim_diagnostic_name(h, i)))
                    .collect(),
            })
        }
    }

    /// Advance by `steps` iterations.
    pub fn run(&mut self, steps: u32) -> Result<()> {
        // SAFETY: the handle is live and exclusively borrowed.
        check(unsafe { sys::cf_sim_run(self.handle.as_ptr(), steps.into()) })
    }

    /// Iterations advanced since creation.
    pub fn steps(&self) -> u64 {
        // SAFETY: the handle is live.
        unsafe { sys::cf_sim_steps(self.handle.as_ptr()) as u64 }
    }

    /// Grid extents; the last is 1 for 2D simulations.
    pub fn dims(&self) -> [usize; 3] {
        self.dims
    }

    /// Whether the grid is three-dimensional.
    pub fn is_3d(&self) -> bool {
        self.dims[2] > 1
    }

    /// Names accepted by [`slice`](Self::slice).
    pub fn fields(&self) -> &[String] {
        &self.fields
    }

    /// Read the plane of `field` where coordinate `axis` equals `index`.
    pub fn slice(&mut self, field: &str, axis: Axis, index: usize) -> Result<Slice> {
        let id = position(&self.fields, field, "field")?;
        let normal = axis as usize;
        let (a, b) = match axis {
            Axis::X => (1, 2),
            Axis::Y => (0, 2),
            Axis::Z => (0, 1),
        };
        let (na, nb) = (self.dims[a], self.dims[b]);
        let mut values = vec![0.0; na * nb];
        // SAFETY: the buffer holds one value per cell of the plane; the engine
        // validates `index` before writing.
        check(unsafe {
            sys::cf_sim_read_slice(
                self.handle.as_ptr(),
                id,
                normal as c_int,
                index as i64,
                values.as_mut_ptr(),
            )
        })?;
        Ok(Slice { na, nb, values })
    }

    /// Current value of every scalar diagnostic, by name.
    pub fn diagnostics(&mut self) -> Vec<(String, f64)> {
        let h = self.handle.as_ptr();
        self.diagnostics
            .iter()
            .enumerate()
            // SAFETY: the handle is live and the index is in range.
            .map(|(i, name)| (name.clone(), unsafe { sys::cf_sim_diagnostic(h, i as c_int) }))
            .collect()
    }

    /// Current value of one diagnostic.
    pub fn diagnostic(&mut self, name: &str) -> Result<f64> {
        let id = position(&self.diagnostics, name, "diagnostic")?;
        // SAFETY: the handle is live and the index is in range.
        Ok(unsafe { sys::cf_sim_diagnostic(self.handle.as_ptr(), id) })
    }

    /// The characteristic profile of this scenario.
    pub fn profile(&mut self) -> Result<Profile> {
        let h = self.handle.as_ptr();
        // SAFETY: the handle is live; both buffers hold `cf_sim_profile_length` values.
        unsafe {
            let mut values = vec![0.0; sys::cf_sim_profile_length(h) as usize];
            let mut reference =
                (sys::cf_sim_profile_has_reference(h) == 1).then(|| vec![0.0; values.len()]);
            let out = reference.as_mut().map_or(std::ptr::null_mut(), |r| r.as_mut_ptr());
            check(sys::cf_sim_read_profile(h, values.as_mut_ptr(), out))?;
            Ok(Profile { name: text(sys::cf_sim_profile_name(h)), values, reference })
        }
    }

    /// Write every field to a legacy-VTK file for ParaView.
    pub fn write_vtk(&mut self, path: impl AsRef<Path>) -> Result<()> {
        let path = c_path(path.as_ref())?;
        // SAFETY: the handle is live and `path` is NUL-terminated.
        check(unsafe { sys::cf_sim_write_vtk(self.handle.as_ptr(), path.as_ptr()) })
    }

    /// Whether checkpoints work for this simulation.
    pub fn supports_checkpoints(&self) -> bool {
        // SAFETY: the handle is live.
        unsafe { sys::cf_sim_checkpoint_supported(self.handle.as_ptr()) == 1 }
    }

    /// Save the populations to a NumPy `.npy` file.
    pub fn save_checkpoint(&mut self, path: impl AsRef<Path>) -> Result<()> {
        let path = c_path(path.as_ref())?;
        // SAFETY: the handle is live and `path` is NUL-terminated.
        check(unsafe { sys::cf_sim_save_checkpoint(self.handle.as_ptr(), path.as_ptr()) })
    }

    /// Restore populations saved from a simulation with the same setup. The step
    /// counter is not part of a checkpoint and keeps its value.
    pub fn load_checkpoint(&mut self, path: impl AsRef<Path>) -> Result<()> {
        let path = c_path(path.as_ref())?;
        // SAFETY: the handle is live and `path` is NUL-terminated.
        check(unsafe { sys::cf_sim_load_checkpoint(self.handle.as_ptr(), path.as_ptr()) })
    }
}

impl Drop for Simulation {
    fn drop(&mut self) {
        // SAFETY: the handle is live and never used again.
        unsafe { sys::cf_sim_destroy(self.handle.as_ptr()) }
    }
}

/// Version of the loaded library.
pub fn version() -> String {
    // SAFETY: returns a static string.
    unsafe { text(sys::cf_version()) }
}

/// Whether the loaded library can import STL/OBJ meshes.
pub fn geometry_available() -> bool {
    // SAFETY: no preconditions.
    unsafe { sys::cf_geometry_available() == 1 }
}

/// Relaxation rate for a kinematic viscosity: `omega = 1 / (3 nu + 1/2)`.
pub fn omega_for_viscosity(nu: f64) -> f64 {
    1.0 / (3.0 * nu + 0.5)
}

/// Kinematic viscosity for a relaxation rate; the inverse of [`omega_for_viscosity`].
pub fn viscosity(omega: f64) -> f64 {
    (1.0 / omega - 0.5) / 3.0
}

/// Raw handle for `setup`, NULL if the engine rejected it.
fn create(setup: &Setup) -> Result<*mut sys::CfSim> {
    // SAFETY: constructors validate their arguments and report failure as NULL.
    Ok(unsafe {
        match *setup {
            Setup::Cavity2D { nx, ny, omega, lid_velocity, collision } => {
                sys::cf_sim_create_cavity2d(nx, ny, omega, lid_velocity, collision as c_int)
            }
            Setup::Cavity3D { nx, ny, nz, omega, lid_velocity } => {
                sys::cf_sim_create_cavity3d(nx, ny, nz, omega, lid_velocity)
            }
            Setup::Poiseuille { nx, ny, omega, force } => {
                sys::cf_sim_create_poiseuille2d(nx, ny, omega, force)
            }
            Setup::RayleighBenard {
                nx,
                ny,
                rayleigh,
                prandtl,
                free_fall_velocity,
                perturbation,
            } => sys::cf_sim_create_rayleigh_benard(
                nx,
                ny,
                rayleigh,
                prandtl,
                free_fall_velocity,
                perturbation,
            ),
            Setup::ShanChen { nx, ny, omega, g, rho0, noise } => {
                sys::cf_sim_create_shan_chen(nx, ny, omega, g, rho0, noise)
            }
            Setup::Droplet { nx, ny, omega, g, rho_liquid, rho_vapour, radius } => {
                sys::cf_sim_create_shan_chen_droplet(
                    nx, ny, omega, g, rho_liquid, rho_vapour, radius,
                )
            }
            Setup::Mixture { nx, ny, omega, g, mean_density, noise } => {
                sys::cf_sim_create_shan_chen_mixture(nx, ny, omega, g, mean_density, noise)
            }
            Setup::Porous { nx, ny, omega, force, solid_fraction } => {
                sys::cf_sim_create_porous(nx, ny, omega, force, solid_fraction)
            }
            Setup::WindTunnel { omega, inflow, ref obstacle, backend } => {
                return create_wind_tunnel(omega, inflow, obstacle, backend);
            }
        }
    })
}

fn create_wind_tunnel(
    omega: f64,
    inflow: f64,
    obstacle: &Obstacle,
    backend: Backend,
) -> Result<*mut sys::CfSim> {
    let backend = backend as c_int;
    match obstacle {
        Obstacle::Sphere { dims: [nx, ny, nz], center: [cx, cy, cz], radius } => {
            // SAFETY: the constructor validates its arguments.
            Ok(unsafe {
                sys::cf_sim_create_wind_tunnel(
                    *nx, *ny, *nz, omega, inflow, *cx, *cy, *cz, *radius, backend,
                )
            })
        }
        Obstacle::Mesh { path, resolution, padding: [up, down, lateral] } => {
            let path = c_path(path)?;
            // SAFETY: `path` is NUL-terminated and outlives the call.
            Ok(unsafe {
                sys::cf_sim_create_wind_tunnel_stl(
                    path.as_ptr(),
                    *resolution,
                    *up,
                    *down,
                    *lateral,
                    omega,
                    inflow,
                    backend,
                )
            })
        }
    }
}

fn position(names: &[String], name: &str, kind: &str) -> Result<c_int> {
    names
        .iter()
        .position(|n| n == name)
        .map(|i| i as c_int)
        .ok_or_else(|| Error(format!("no {kind} named '{name}'")))
}

fn check(status: c_int) -> Result<()> {
    if status == 0 { Ok(()) } else { Err(last_error()) }
}

fn last_error() -> Error {
    // SAFETY: returns a valid string for the current thread.
    Error(unsafe { text(sys::cf_last_error()) })
}

/// Copy a C string returned by the engine.
///
/// # Safety
/// `s` must be NULL or point to a NUL-terminated string.
unsafe fn text(s: *const c_char) -> String {
    if s.is_null() {
        return String::new();
    }
    // SAFETY: guaranteed by the caller.
    unsafe { CStr::from_ptr(s) }.to_string_lossy().into_owned()
}

fn c_path(path: &Path) -> Result<CString> {
    let utf8 = path.to_str().ok_or_else(|| Error("path is not valid UTF-8".into()))?;
    CString::new(utf8).map_err(|_| Error("path contains a NUL byte".into()))
}
