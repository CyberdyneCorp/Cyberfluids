//! The validation suite: runs that are compared with analytic solutions, conservation
//! laws or stored reference data. The studio and `--check` share it.
//!
//! These checks exercise the installed library end to end. They complement the C++
//! tests, which cover the same physics in more depth.

use std::path::PathBuf;

use cyberfluids::{Axis, Backend, Collision, Obstacle, Result, Setup, Simulation, Slice};

/// How a check went.
#[derive(Debug, Clone, PartialEq)]
pub enum Outcome {
    /// Every measurement is within its limit.
    Passed(Vec<Measurement>),
    /// At least one measurement is out of its limit.
    Failed(Vec<Measurement>),
    /// The check does not apply to this library or machine.
    Skipped(String),
    /// The engine reported an error.
    Error(String),
}

impl Outcome {
    pub fn is_failure(&self) -> bool {
        matches!(self, Self::Failed(_) | Self::Error(_))
    }

    /// One line per measurement, or the reason there are none.
    pub fn details(&self) -> Vec<String> {
        match self {
            Self::Passed(m) | Self::Failed(m) => m.iter().map(Measurement::describe).collect(),
            Self::Skipped(reason) => vec![reason.clone()],
            Self::Error(message) => vec![message.clone()],
        }
    }
}

/// Acceptable values of a measurement.
#[derive(Debug, Clone, Copy, PartialEq)]
pub enum Limit {
    Below(f64),
    Above(f64),
    /// Exactly zero.
    Zero,
}

/// A measured value and its limit.
#[derive(Debug, Clone, PartialEq)]
pub struct Measurement {
    pub what: &'static str,
    pub value: f64,
    pub limit: Limit,
}

impl Measurement {
    /// NaN is never within a limit.
    pub fn is_within(&self) -> bool {
        match self.limit {
            Limit::Below(limit) => self.value < limit,
            Limit::Above(limit) => self.value > limit,
            Limit::Zero => self.value == 0.0,
        }
    }

    fn describe(&self) -> String {
        let limit = match self.limit {
            Limit::Below(limit) => format!("< {}", number(limit)),
            Limit::Above(limit) => format!("> {}", number(limit)),
            Limit::Zero => "0".into(),
        };
        format!("{}: {} (must be {limit})", self.what, number(self.value))
    }
}

/// Format a number compactly: plain when that is short, scientific otherwise.
pub fn number(v: f64) -> String {
    if v != 0.0 && !(1e-3..1e5).contains(&v.abs()) {
        return format!("{v:.2e}");
    }
    let text = format!("{v:.4}");
    let trimmed = text.trim_end_matches('0').trim_end_matches('.');
    if trimmed == "-0" { "0".into() } else { trimmed.into() }
}

fn below(what: &'static str, value: f64, limit: f64) -> Measurement {
    Measurement { what, value, limit: Limit::Below(limit) }
}

fn above(what: &'static str, value: f64, limit: f64) -> Measurement {
    Measurement { what, value, limit: Limit::Above(limit) }
}

/// What a check body returns; `Err` holds the reason for skipping.
type Findings = Result<std::result::Result<Vec<Measurement>, String>>;

/// One entry of the suite.
#[derive(Clone, Copy)]
pub struct Check {
    pub name: &'static str,
    /// What the result is compared with.
    pub against: &'static str,
    body: fn() -> Findings,
}

impl Check {
    pub fn run(&self) -> Outcome {
        match (self.body)() {
            Ok(Ok(found)) if found.iter().all(Measurement::is_within) => Outcome::Passed(found),
            Ok(Ok(found)) => Outcome::Failed(found),
            Ok(Err(reason)) => Outcome::Skipped(reason),
            Err(error) => Outcome::Error(error.to_string()),
        }
    }
}

/// The suite, in the order it runs.
pub const ALL: &[Check] = &[
    Check { name: "Cavity 2D", against: "Palabos reference data", body: cavity_2d },
    Check { name: "Cavity 3D", against: "Palabos reference data", body: cavity_3d },
    Check { name: "Collision models", against: "BGK solution", body: collision_models },
    Check { name: "Channel flow", against: "analytic parabola", body: channel },
    Check { name: "Porous medium", against: "Darcy's law", body: porous },
    Check { name: "Thermal convection", against: "critical Rayleigh number", body: convection },
    Check { name: "Phase separation", against: "critical attraction", body: phase_separation },
    Check { name: "Surface tension", against: "Laplace's law", body: laplace },
    Check { name: "Oil and water", against: "critical repulsion", body: mixture },
    Check { name: "Wind tunnel", against: "no-slip and wake", body: wind_tunnel },
    Check { name: "Checkpoint", against: "uninterrupted run", body: checkpoint },
    Check { name: "STL import", against: "mesh volume", body: stl_import },
    Check { name: "CUDA backend", against: "CPU solution", body: || gpu(Backend::Cuda) },
    Check { name: "OpenCL backend", against: "CPU solution", body: || gpu(Backend::OpenCl) },
];

// --- Cavities ------------------------------------------------------------------------

const PALABOS_2D: &str = include_str!("../../tests/oracle/cavity2d_palabos.csv");
const PALABOS_3D: &str = include_str!("../../tests/oracle/cavity3d_palabos.csv");
/// Parameters the reference data was generated with.
const PALABOS_OMEGA: f64 = 1.0 / 0.6;
const PALABOS_LID: f64 = 0.05;

/// Largest and root-mean-square deviation from a Palabos centreline file, as fractions
/// of the lid speed. `velocity(vertical, coordinate)` samples the simulation. Boundary
/// nodes are skipped because the two codes treat walls differently.
fn palabos_deviation(csv: &str, n: usize, velocity: impl Fn(bool, usize) -> Vec<f64>) -> [f64; 2] {
    let (mut max, mut squares, mut count) = (0.0f64, 0.0, 0usize);
    for line in csv.lines().skip(1).filter(|l| !l.is_empty()) {
        let mut columns = line.split(',');
        let vertical = columns.next() == Some("vertical");
        let coordinate: usize = columns.next().and_then(|c| c.parse().ok()).expect("valid CSV");
        if coordinate == 0 || coordinate >= n - 1 {
            continue;
        }
        for (reference, u) in columns.zip(velocity(vertical, coordinate)) {
            let e = (u - reference.parse::<f64>().expect("valid CSV")) / PALABOS_LID;
            max = max.max(e.abs());
            squares += e * e;
            count += 1;
        }
    }
    [max, (squares / count as f64).sqrt()]
}

fn cavity_2d() -> Findings {
    const N: usize = 64;
    let mut sim = Simulation::new(&Setup::Cavity2D {
        nx: N as i64,
        ny: N as i64,
        omega: PALABOS_OMEGA,
        lid_velocity: PALABOS_LID,
        collision: Collision::Bgk,
    })?;
    sim.run(40_000)?;
    let u = planes(&mut sim, &["ux", "uy"], Axis::Z, 0)?;
    let [max, rms] = palabos_deviation(PALABOS_2D, N, |vertical, c| {
        let (x, y) = if vertical { (N / 2, c) } else { (c, N / 2) };
        u.iter().map(|s| s.at(x, y)).collect()
    });
    Ok(Ok(vec![
        below("largest deviation / lid speed", max, 0.07),
        below("RMS deviation / lid speed", rms, 0.015),
    ]))
}

fn cavity_3d() -> Findings {
    const N: usize = 20;
    let mut sim = Simulation::new(&Setup::Cavity3D {
        nx: N as i64,
        ny: N as i64,
        nz: N as i64,
        omega: PALABOS_OMEGA,
        lid_velocity: PALABOS_LID,
    })?;
    sim.run(8_000)?;
    let u = planes(&mut sim, &["ux", "uy", "uz"], Axis::Y, N / 2)?;
    let [max, rms] = palabos_deviation(PALABOS_3D, N, |vertical, c| {
        let (x, z) = if vertical { (N / 2, c) } else { (c, N / 2) };
        u.iter().map(|s| s.at(x, z)).collect()
    });
    Ok(Ok(vec![
        below("largest deviation / lid speed", max, 0.16),
        below("RMS deviation / lid speed", rms, 0.03),
    ]))
}

/// All collision models solve the same equations, so their steady states must agree up
/// to discretization error.
fn collision_models() -> Findings {
    let solve = |collision| -> Result<Slice> {
        let mut sim = Simulation::new(&Setup::Cavity2D {
            nx: 48,
            ny: 48,
            omega: 1.5,
            lid_velocity: 0.05,
            collision,
        })?;
        sim.run(10_000)?;
        sim.slice("ux", Axis::Z, 0)
    };
    let bgk = solve(Collision::Bgk)?;
    let deviation = |collision| Ok(rms_difference(&solve(collision)?, &bgk) / 0.05);
    Ok(Ok(vec![
        below("TRT deviation / lid speed", deviation(Collision::Trt)?, 0.01),
        below("MRT deviation / lid speed", deviation(Collision::Mrt)?, 0.01),
        below("regularized deviation / lid speed", deviation(Collision::Regularized)?, 0.01),
    ]))
}

// --- Driven and thermal flows --------------------------------------------------------

fn channel() -> Findings {
    let setup = Setup::Poiseuille { nx: 4, ny: 31, omega: 1.0, force: 1e-5 };
    let mut sim = Simulation::new(&setup)?;
    let mass = sim.diagnostic("total mass")?;
    sim.run(15_000)?;
    let profile = sim.profile()?;
    let exact = profile.reference.unwrap_or_default();
    let peak = exact.iter().copied().fold(0.0, f64::max);
    let error =
        profile.values.iter().zip(&exact).map(|(u, e)| (u - e).abs() / peak).fold(0.0, f64::max);
    let drift = (sim.diagnostic("total mass")? / mass - 1.0).abs();
    Ok(Ok(vec![
        below("largest error / peak speed", error, 0.01),
        below("relative mass drift", drift, 1e-9),
    ]))
}

fn porous() -> Findings {
    let mut worst = 0.0f64;
    for solid_fraction in [0.05, 0.1, 0.2] {
        let setup = Setup::Porous { nx: 16, ny: 16, omega: 1.0, force: 1e-5, solid_fraction };
        let mut sim = Simulation::new(&setup)?;
        sim.run(2_000)?;
        let exact = sim.diagnostic("Darcy flux (analytic)")?;
        worst = worst.max((sim.diagnostic("mean flux")? / exact - 1.0).abs());
    }
    Ok(Ok(vec![below("largest relative flux error", worst, 1e-6)]))
}

fn convection() -> Findings {
    let solve = |rayleigh| -> Result<[f64; 2]> {
        let mut sim = Simulation::new(&Setup::RayleighBenard {
            nx: 40,
            ny: 20,
            rayleigh,
            prandtl: 1.0,
            free_fall_velocity: 0.1,
            perturbation: 1e-3,
        })?;
        sim.run(20_000)?;
        Ok([sim.diagnostic("Nusselt number")?, sim.diagnostic("kinetic energy")?])
    };
    let [conducting, still] = solve(700.0)?;
    let [convecting, moving] = solve(10_000.0)?;
    Ok(Ok(vec![
        below("|Nu - 1| at Ra = 700", (conducting - 1.0).abs(), 1e-3),
        above("Nu at Ra = 10000", convecting, 1.5),
        above("kinetic energy ratio", moving / still, 1e4),
    ]))
}

// --- Multiphase ----------------------------------------------------------------------

fn phase_separation() -> Findings {
    let contrast = |g| -> Result<[f64; 2]> {
        let setup = Setup::ShanChen { nx: 64, ny: 64, omega: 1.0, g, rho0: 1.0, noise: 0.01 };
        let mut sim = Simulation::new(&setup)?;
        let mass = sim.diagnostic("total mass")?;
        sim.run(4_000)?;
        let contrast = sim.diagnostic("max density")? - sim.diagnostic("min density")?;
        Ok([contrast, (sim.diagnostic("total mass")? / mass - 1.0).abs()])
    };
    let [separated, drift] = contrast(-5.0)?;
    let [uniform, _] = contrast(-2.0)?;
    Ok(Ok(vec![
        above("density contrast at G = -5", separated, 1.0),
        below("density contrast at G = -2", uniform, 0.05),
        below("relative mass drift", drift, 1e-6),
    ]))
}

/// The pressure jump across a droplet times its radius is the surface tension, which
/// must not depend on the radius.
fn laplace() -> Findings {
    const N: usize = 80;
    let tension = |radius: f64| -> Result<f64> {
        let mut sim = Simulation::new(&Setup::Droplet {
            nx: N as i64,
            ny: N as i64,
            omega: 1.0,
            g: -5.0,
            rho_liquid: 1.87,
            rho_vapour: 0.12,
            radius,
        })?;
        sim.run(6_000)?;
        let p = sim.slice("pressure", Axis::Z, 0)?;
        Ok((p.at(N / 2, N / 2) - p.at(3, 3)) * radius)
    };
    let (small, large) = (tension(12.0)?, tension(24.0)?);
    Ok(Ok(vec![
        above("surface tension", small, 0.0),
        below("relative change from R = 12 to 24", (large / small - 1.0).abs(), 0.1),
    ]))
}

fn mixture() -> Findings {
    let solve = |g| -> Result<[f64; 2]> {
        let setup =
            Setup::Mixture { nx: 64, ny: 64, omega: 1.0, g, mean_density: 0.7, noise: 0.035 };
        let mut sim = Simulation::new(&setup)?;
        let mass = sim.diagnostic("mass A")?;
        sim.run(3_000)?;
        Ok([sim.diagnostic("segregation")?, (sim.diagnostic("mass A")? / mass - 1.0).abs()])
    };
    let [separated, drift] = solve(1.8)?;
    let [mixed, _] = solve(1.2)?;
    Ok(Ok(vec![
        above("segregation at G = 1.8", separated, 0.5),
        below("segregation at G = 1.2", mixed, 0.1),
        below("relative mass drift", drift, 1e-6),
    ]))
}

// --- Wind tunnel ---------------------------------------------------------------------

const INFLOW: f64 = 0.05;

fn sphere_tunnel(backend: Backend) -> Setup {
    let omega = cyberfluids::omega_for_viscosity(INFLOW * 8.0 / 20.0); // Re = 20
    let obstacle = Obstacle::Sphere { dims: [48, 24, 24], center: [14.0, 12.0, 12.0], radius: 4.0 };
    Setup::WindTunnel { omega, inflow: INFLOW, obstacle, backend }
}

fn wind_tunnel() -> Findings {
    let mut sim = Simulation::new(&sphere_tunnel(Backend::Cpu))?;
    sim.run(2_000)?;
    let speed = sim.slice("speed", Axis::Z, 12)?;
    let ux = sim.slice("ux", Axis::Z, 12)?;
    Ok(Ok(vec![
        below("speed inside the sphere / inflow", speed.at(14, 12) / INFLOW, 0.1),
        below("speed in the wake / inflow", ux.at(20, 12) / INFLOW, 0.5),
        above("speed upstream / inflow", ux.at(2, 4) / INFLOW, 0.8),
    ]))
}

fn gpu(backend: Backend) -> Findings {
    if !backend.is_available() {
        return Ok(Err("not built into this library, or no device present".into()));
    }
    let solve = |backend| -> Result<Vec<Slice>> {
        let mut sim = Simulation::new(&sphere_tunnel(backend))?;
        sim.run(500)?;
        planes(&mut sim, &["ux", "uy", "uz"], Axis::Z, 12)
    };
    let (cpu, gpu) = (solve(Backend::Cpu)?, solve(backend)?);
    let worst = cpu.iter().zip(&gpu).map(|(a, b)| max_difference(a, b)).fold(0.0, f64::max);
    Ok(Ok(vec![below("largest deviation / inflow", worst / INFLOW, 1e-3)]))
}

// --- Files ---------------------------------------------------------------------------

/// A file in the temporary directory, deleted on drop.
struct TempFile(PathBuf);

impl TempFile {
    fn new(name: &str) -> Self {
        Self(std::env::temp_dir().join(format!("cyberfluids-{}-{name}", std::process::id())))
    }
}

impl Drop for TempFile {
    fn drop(&mut self) {
        let _ = std::fs::remove_file(&self.0);
    }
}

fn checkpoint() -> Findings {
    let file = TempFile::new("checkpoint.npy");
    let setup = Setup::Cavity3D { nx: 16, ny: 16, nz: 16, omega: 1.5, lid_velocity: 0.05 };
    let mut original = Simulation::new(&setup)?;
    original.run(100)?;
    original.save_checkpoint(&file.0)?;
    original.run(50)?;

    let mut resumed = Simulation::new(&setup)?;
    resumed.load_checkpoint(&file.0)?;
    resumed.run(50)?;
    let difference =
        max_difference(&original.slice("speed", Axis::Y, 8)?, &resumed.slice("speed", Axis::Y, 8)?);
    Ok(Ok(vec![Measurement { what: "largest difference", value: difference, limit: Limit::Zero }]))
}

/// Voxelize a cube and compare the solid volume with the mesh.
fn stl_import() -> Findings {
    const RESOLUTION: i32 = 16;
    if !cyberfluids::geometry_available() {
        return Ok(Err("the library was built without CYBERFLUIDS_GEOMETRY".into()));
    }
    let file = TempFile::new("cube.stl");
    let mesh = include_bytes!("../../tests/geometry/cube.stl");
    if let Err(error) = std::fs::write(&file.0, mesh) {
        return Ok(Err(format!("cannot write a temporary file: {error}")));
    }
    let mut sim = Simulation::new(&Setup::WindTunnel {
        omega: 1.5,
        inflow: INFLOW,
        obstacle: Obstacle::Mesh {
            path: file.0.clone(),
            resolution: RESOLUTION,
            padding: [4, 4, 4],
        },
        backend: Backend::Cpu,
    })?;
    let mut volume = 0.0;
    for z in 0..sim.dims()[2] {
        volume += sim.slice("solid", Axis::Z, z)?.values.iter().sum::<f64>();
    }
    let error = (volume / f64::from(RESOLUTION.pow(3)) - 1.0).abs();
    Ok(Ok(vec![below("relative volume error", error, 0.05)]))
}

// --- Helpers -------------------------------------------------------------------------

fn planes(sim: &mut Simulation, fields: &[&str], axis: Axis, index: usize) -> Result<Vec<Slice>> {
    fields.iter().map(|f| sim.slice(f, axis, index)).collect()
}

/// Largest absolute difference; NaN if either side has one.
fn max_difference(a: &Slice, b: &Slice) -> f64 {
    a.values
        .iter()
        .zip(&b.values)
        .map(|(x, y)| (x - y).abs())
        .fold(0.0, |m, d| if d.is_nan() || m.is_nan() { f64::NAN } else { m.max(d) })
}

fn rms_difference(a: &Slice, b: &Slice) -> f64 {
    let squares: f64 = a.values.iter().zip(&b.values).map(|(x, y)| (x - y).powi(2)).sum();
    (squares / a.values.len() as f64).sqrt()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn limits_reject_nan() {
        assert!(!below("x", f64::NAN, 1.0).is_within());
        assert!(!above("x", f64::NAN, 1.0).is_within());
    }

    #[test]
    fn a_wrong_solution_fails_against_palabos() {
        let [max, rms] = palabos_deviation(PALABOS_2D, 64, |_, _| vec![0.0, 0.0]);
        assert!(max > 0.07 && rms > 0.015, "a fluid at rest must not pass: {max} {rms}");
    }

    #[test]
    fn outcomes_follow_their_measurements() {
        let check = |body| Check { name: "", against: "", body }.run();
        assert!(matches!(check(|| Ok(Ok(vec![below("x", 0.5, 1.0)]))), Outcome::Passed(_)));
        let mixed = check(|| Ok(Ok(vec![below("x", 0.5, 1.0), above("y", 0.5, 1.0)])));
        assert!(mixed.is_failure());
        assert!(!check(|| Ok(Err("n/a".into()))).is_failure());
    }

    #[test]
    fn numbers_are_compact() {
        assert_eq!(number(0.05), "0.05");
        assert_eq!(number(0.0), "0");
        assert_eq!(number(-12.5), "-12.5");
        assert_eq!(number(1.5e-7), "1.50e-7");
    }
}
