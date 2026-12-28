//! The catalogue of scenarios and their adjustable parameters.

use std::path::PathBuf;

use cyberfluids::{Backend, Collision, Obstacle, Setup, omega_for_viscosity};

/// How a parameter's slider maps to its value.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Scale {
    /// Whole numbers, evenly spaced.
    Integer,
    /// Real numbers, evenly spaced.
    Linear,
    /// Real numbers, evenly spaced in the logarithm.
    Log,
}

/// One adjustable parameter.
#[derive(Debug, Clone, Copy)]
pub struct Param {
    pub label: &'static str,
    pub min: f64,
    pub max: f64,
    pub default: f64,
    pub scale: Scale,
}

const fn param(label: &'static str, scale: Scale, min: f64, default: f64, max: f64) -> Param {
    Param { label, min, max, default, scale }
}

/// Choices that are not numbers. Each applies only to some scenarios.
#[derive(Debug, Clone, PartialEq)]
pub struct Options {
    /// Collision model ([`Scenario::has_collision`]).
    pub collision: Collision,
    /// Where to run ([`Scenario::has_backend`]).
    pub backend: Backend,
    /// Obstacle mesh; `None` is a sphere ([`Scenario::has_mesh`]).
    pub mesh: Option<PathBuf>,
}

impl Default for Options {
    fn default() -> Self {
        Self { collision: Collision::Bgk, backend: Backend::Cpu, mesh: None }
    }
}

/// Everything the studio can simulate.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Scenario {
    Cavity2D,
    Cavity3D,
    Poiseuille,
    RayleighBenard,
    ShanChen,
    Droplet,
    Mixture,
    Porous,
    WindTunnel,
}

use Scale::{Integer, Linear, Log};

impl Scenario {
    pub const ALL: [Self; 9] = [
        Self::Cavity2D,
        Self::Cavity3D,
        Self::Poiseuille,
        Self::WindTunnel,
        Self::RayleighBenard,
        Self::ShanChen,
        Self::Droplet,
        Self::Mixture,
        Self::Porous,
    ];

    pub fn title(self) -> &'static str {
        match self {
            Self::Cavity2D => "Lid-driven cavity",
            Self::Cavity3D => "Lid-driven cavity 3D",
            Self::Poiseuille => "Channel flow",
            Self::RayleighBenard => "Thermal convection",
            Self::ShanChen => "Phase separation",
            Self::Droplet => "Droplet",
            Self::Mixture => "Oil and water",
            Self::Porous => "Porous medium",
            Self::WindTunnel => "Wind tunnel",
        }
    }

    /// The model behind the scenario.
    pub fn model(self) -> &'static str {
        match self {
            Self::Cavity2D => "D2Q9",
            Self::Cavity3D => "D3Q19, BGK",
            Self::Poiseuille => "D2Q9, Guo forcing",
            Self::RayleighBenard => "D2Q9 + D2Q5, Boussinesq",
            Self::ShanChen | Self::Droplet => "D2Q9, Shan-Chen",
            Self::Mixture => "2 x D2Q9, Shan-Chen",
            Self::Porous => "D2Q9, partial bounce-back",
            Self::WindTunnel => "D3Q19, voxelized obstacle",
        }
    }

    /// What to look for when running it.
    pub fn hint(self) -> &'static str {
        match self {
            Self::Cavity2D => "The lid drags the fluid into one large vortex with corner eddies.",
            Self::Cavity3D => "Move the slice to see how the side walls weaken the vortex.",
            Self::Poiseuille => "The profile settles onto the analytic parabola.",
            Self::RayleighBenard => "Rolls form only above a Rayleigh number of about 1708.",
            Self::ShanChen => "Liquid and vapour separate when G is below about -4.",
            Self::Droplet => "Surface tension keeps the pressure higher inside the droplet.",
            Self::Mixture => "The fluids separate when G times the density exceeds about 1.",
            Self::Porous => "The flux settles on the value given by Darcy's law.",
            Self::WindTunnel => "A slow wake forms behind the obstacle.",
        }
    }

    pub fn params(self) -> &'static [Param] {
        match self {
            Self::Cavity2D => {
                const P: &[Param] = &[
                    param("Grid size", Integer, 32.0, 128.0, 256.0),
                    param("Reynolds number", Log, 10.0, 400.0, 1000.0),
                    param("Lid speed", Linear, 0.02, 0.1, 0.15),
                ];
                P
            }
            Self::Cavity3D => {
                const P: &[Param] = &[
                    param("Grid size", Integer, 16.0, 32.0, 64.0),
                    param("Reynolds number", Log, 10.0, 100.0, 300.0),
                    param("Lid speed", Linear, 0.02, 0.1, 0.15),
                ];
                P
            }
            Self::Poiseuille => {
                const P: &[Param] = &[
                    param("Channel height", Integer, 11.0, 41.0, 101.0),
                    param("Relaxation rate", Linear, 0.6, 1.0, 1.9),
                    param("Peak speed", Linear, 0.005, 0.05, 0.1),
                ];
                P
            }
            Self::RayleighBenard => {
                const P: &[Param] = &[
                    param("Plate spacing", Integer, 20.0, 50.0, 100.0),
                    param("Rayleigh number", Log, 500.0, 10_000.0, 100_000.0),
                    param("Prandtl number", Log, 0.5, 1.0, 5.0),
                ];
                P
            }
            Self::ShanChen => {
                const P: &[Param] = &[
                    param("Grid size", Integer, 64.0, 128.0, 256.0),
                    param("Attraction G", Linear, -5.5, -5.0, -2.0),
                ];
                P
            }
            Self::Droplet => {
                const P: &[Param] = &[
                    param("Grid size", Integer, 80.0, 100.0, 200.0),
                    param("Radius", Integer, 10.0, 24.0, 36.0),
                ];
                P
            }
            Self::Mixture => {
                const P: &[Param] = &[
                    param("Grid size", Integer, 64.0, 128.0, 256.0),
                    param("Repulsion G", Linear, 1.0, 1.8, 1.9),
                    param("Mean density", Linear, 0.5, 0.7, 0.75),
                ];
                P
            }
            Self::Porous => {
                const P: &[Param] = &[
                    param("Grid size", Integer, 16.0, 64.0, 128.0),
                    param("Solid fraction", Log, 0.01, 0.1, 0.9),
                    param("Body force", Log, 1e-6, 1e-5, 1e-4),
                ];
                P
            }
            Self::WindTunnel => {
                const P: &[Param] = &[
                    param("Obstacle size", Integer, 8.0, 14.0, 32.0),
                    param("Reynolds number", Log, 5.0, 50.0, 100.0),
                    param("Inflow speed", Linear, 0.02, 0.05, 0.08),
                ];
                P
            }
        }
    }

    pub fn defaults(self) -> Vec<f64> {
        self.params().iter().map(|p| p.default).collect()
    }

    pub fn has_collision(self) -> bool {
        self == Self::Cavity2D
    }

    pub fn has_backend(self) -> bool {
        self == Self::WindTunnel
    }

    pub fn has_mesh(self) -> bool {
        self == Self::WindTunnel
    }

    /// Engine setup for parameter `values`, ordered as in [`params`](Self::params).
    pub fn setup(self, values: &[f64], options: &Options) -> Setup {
        let size = values[0].round() as i64;
        match self {
            Self::Cavity2D => Setup::Cavity2D {
                nx: size,
                ny: size,
                omega: omega_for_reynolds(values[2], size as f64, values[1]),
                lid_velocity: values[2],
                collision: options.collision,
            },
            Self::Cavity3D => Setup::Cavity3D {
                nx: size,
                ny: size,
                nz: size,
                omega: omega_for_reynolds(values[2], size as f64, values[1]),
                lid_velocity: values[2],
            },
            Self::Poiseuille => {
                let (omega, height) = (values[1], size as f64);
                // Peak speed of the parabola: u = F H^2 / (8 nu).
                let force = 8.0 * cyberfluids::viscosity(omega) * values[2] / (height * height);
                Setup::Poiseuille { nx: 2 * size, ny: size, omega, force }
            }
            Self::RayleighBenard => Setup::RayleighBenard {
                nx: 2 * size,
                ny: size,
                rayleigh: values[1],
                prandtl: values[2],
                free_fall_velocity: 0.1,
                perturbation: 0.01,
            },
            Self::ShanChen => Setup::ShanChen {
                nx: size,
                ny: size,
                omega: 1.0,
                g: values[1],
                rho0: 1.0,
                noise: 0.01,
            },
            // The coexistence densities below belong to G = -5.
            Self::Droplet => Setup::Droplet {
                nx: size,
                ny: size,
                omega: 1.0,
                g: -5.0,
                rho_liquid: 1.87,
                rho_vapour: 0.12,
                radius: values[1],
            },
            Self::Mixture => Setup::Mixture {
                nx: size,
                ny: size,
                omega: 1.0,
                g: values[1],
                mean_density: values[2],
                noise: 0.05 * values[2],
            },
            Self::Porous => Setup::Porous {
                nx: size,
                ny: size,
                omega: 1.0,
                force: values[2],
                solid_fraction: values[1],
            },
            Self::WindTunnel => Setup::WindTunnel {
                omega: omega_for_reynolds(values[2], size as f64, values[1]),
                inflow: values[2],
                obstacle: obstacle(size, options.mesh.clone()),
                backend: options.backend,
            },
        }
    }
}

/// Relaxation rate for `Re = speed * length / nu`.
fn omega_for_reynolds(speed: f64, length: f64, reynolds: f64) -> f64 {
    omega_for_viscosity(speed * length / reynolds)
}

fn obstacle(size: i64, mesh: Option<PathBuf>) -> Obstacle {
    match mesh {
        Some(path) => {
            let s = size as i32;
            Obstacle::Mesh { path, resolution: s, padding: [s, 3 * s, s] }
        }
        None => {
            let d = size as f64;
            Obstacle::Sphere {
                dims: [5 * size, 3 * size, 3 * size],
                center: [1.5 * d, 1.5 * d, 1.5 * d],
                radius: 0.5 * d,
            }
        }
    }
}

/// The relaxation rate of a setup, if it takes one directly.
pub fn omega(setup: &Setup) -> Option<f64> {
    match *setup {
        Setup::Cavity2D { omega, .. }
        | Setup::Cavity3D { omega, .. }
        | Setup::Poiseuille { omega, .. }
        | Setup::ShanChen { omega, .. }
        | Setup::Droplet { omega, .. }
        | Setup::Mixture { omega, .. }
        | Setup::Porous { omega, .. }
        | Setup::WindTunnel { omega, .. } => Some(omega),
        Setup::RayleighBenard { .. } => None,
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use cyberfluids::{Axis, Simulation};

    /// Every corner of the slider ranges must produce a setup the engine accepts and
    /// that stays finite while the flow starts up.
    #[test]
    fn slider_extremes_build_and_stay_finite() {
        std::thread::scope(|threads| {
            for scenario in Scenario::ALL {
                threads.spawn(move || {
                    for corner in 0..1u32 << (scenario.params().len() - 1) {
                        assert_corner_is_finite(scenario, corner);
                    }
                });
            }
        });
    }

    /// Bit `i` of `corner` selects the maximum of parameter `i + 1`. The grid stays at
    /// its smallest: that is the least stable choice, and the fastest.
    fn assert_corner_is_finite(scenario: Scenario, corner: u32) {
        let values: Vec<f64> = scenario
            .params()
            .iter()
            .enumerate()
            .map(|(i, p)| if i > 0 && corner >> (i - 1) & 1 == 1 { p.max } else { p.min })
            .collect();
        let mut sim = Simulation::new(&scenario.setup(&values, &Options::default())).unwrap();
        sim.run(300).unwrap();
        let field = sim.fields()[0].clone();
        let slice = sim.slice(&field, Axis::Z, sim.dims()[2] / 2).unwrap();
        let finite = slice.values.iter().all(|v| v.is_finite());
        assert!(finite, "{scenario:?} diverges at {values:?}");
    }

    #[test]
    fn defaults_lie_within_their_ranges() {
        for p in Scenario::ALL.iter().flat_map(|s| s.params()) {
            assert!(p.min <= p.default && p.default <= p.max, "{}", p.label);
            assert!(p.scale != Log || p.min > 0.0, "{}", p.label);
        }
    }

    #[test]
    fn channel_force_gives_the_requested_peak() {
        let setup = Scenario::Poiseuille.setup(&[21.0, 1.0, 0.04], &Options::default());
        let mut sim = Simulation::new(&setup).unwrap();
        let reference = sim.profile().unwrap().reference.unwrap();
        assert!((reference[10] - 0.04).abs() < 1e-12);
    }
}
