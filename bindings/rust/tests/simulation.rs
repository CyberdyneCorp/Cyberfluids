//! Integration tests against the loaded `libcyberfluids_c`.

use cyberfluids::*;

fn cavity(nx: i64, ny: i64) -> Setup {
    Setup::Cavity2D { nx, ny, omega: 1.4, lid_velocity: 0.05, collision: Collision::Trt }
}

fn sphere_tunnel(backend: Backend) -> Setup {
    let obstacle = Obstacle::Sphere { dims: [24, 14, 12], center: [8.0, 7.0, 6.0], radius: 2.5 };
    Setup::WindTunnel { omega: 1.5, inflow: 0.05, obstacle, backend }
}

fn every_setup() -> Vec<Setup> {
    vec![
        cavity(12, 10),
        Setup::Cavity3D { nx: 8, ny: 7, nz: 6, omega: 1.4, lid_velocity: 0.05 },
        Setup::Poiseuille { nx: 6, ny: 11, omega: 1.2, force: 1e-5 },
        Setup::RayleighBenard {
            nx: 20,
            ny: 10,
            rayleigh: 5000.0,
            prandtl: 1.0,
            free_fall_velocity: 0.1,
            perturbation: 1e-3,
        },
        Setup::ShanChen { nx: 16, ny: 12, omega: 1.0, g: -5.0, rho0: 1.0, noise: 0.01 },
        Setup::Droplet {
            nx: 24,
            ny: 20,
            omega: 1.0,
            g: -5.0,
            rho_liquid: 1.87,
            rho_vapour: 0.12,
            radius: 6.0,
        },
        Setup::Mixture { nx: 16, ny: 12, omega: 1.0, g: 1.8, mean_density: 0.7, noise: 0.035 },
        Setup::Porous { nx: 10, ny: 8, omega: 1.0, force: 1e-5, solid_fraction: 0.1 },
        sphere_tunnel(Backend::Cpu),
    ]
}

#[test]
fn every_scenario_runs_and_is_readable() {
    for setup in every_setup() {
        let mut sim = Simulation::new(&setup).unwrap();
        sim.run(5).unwrap();
        assert_eq!(sim.steps(), 5);
        for field in sim.fields().to_vec() {
            let slice = sim.slice(&field, Axis::Z, sim.dims()[2] / 2).unwrap();
            assert_eq!((slice.na, slice.nb), (sim.dims()[0], sim.dims()[1]));
            assert!(slice.values.iter().all(|v| v.is_finite()), "{setup:?}: {field}");
        }
        assert!(sim.diagnostics().iter().all(|(_, v)| v.is_finite()));
        let profile = sim.profile().unwrap();
        assert!(!profile.name.is_empty() && !profile.values.is_empty());
    }
}

#[test]
fn slices_follow_the_requested_axis() {
    let mut sim = Simulation::new(&sphere_tunnel(Backend::Cpu)).unwrap();
    sim.run(10).unwrap();
    let x = sim.slice("ux", Axis::X, 9).unwrap();
    let y = sim.slice("ux", Axis::Y, 4).unwrap();
    let z = sim.slice("ux", Axis::Z, 5).unwrap();
    assert_eq!([(x.na, x.nb), (y.na, y.nb), (z.na, z.nb)], [(14, 12), (24, 12), (24, 14)]);
    // All three planes meet at the cell (9, 4, 5).
    assert_eq!(x.at(4, 5), y.at(9, 5));
    assert_eq!(x.at(4, 5), z.at(9, 4));
}

#[test]
fn poiseuille_reference_matches() {
    let setup = Setup::Poiseuille { nx: 4, ny: 21, omega: 1.0, force: 1e-5 };
    let mut sim = Simulation::new(&setup).unwrap();
    sim.run(8000).unwrap();
    let profile = sim.profile().unwrap();
    let exact = profile.reference.unwrap();
    let peak = exact.iter().copied().fold(0.0, f64::max);
    for (u, e) in profile.values.iter().zip(&exact) {
        assert!((u - e).abs() < 0.01 * peak);
    }
}

#[test]
fn checkpoint_resumes_exactly() {
    let path = std::env::temp_dir().join(format!("cyberfluids-rust-{}.npy", std::process::id()));
    let mut a = Simulation::new(&cavity(16, 12)).unwrap();
    a.run(20).unwrap();
    a.save_checkpoint(&path).unwrap();
    a.run(20).unwrap();

    let mut b = Simulation::new(&cavity(16, 12)).unwrap();
    b.load_checkpoint(&path).unwrap();
    b.run(20).unwrap();
    assert_eq!(a.slice("ux", Axis::Z, 0).unwrap(), b.slice("ux", Axis::Z, 0).unwrap());

    assert!(Simulation::new(&cavity(12, 16)).unwrap().load_checkpoint(&path).is_err());
    std::fs::remove_file(path).unwrap();
}

#[test]
fn failures_are_errors() {
    let bad = Setup::Poiseuille { nx: 8, ny: 8, omega: 2.5, force: 1e-5 };
    let message = Simulation::new(&bad).err().unwrap().to_string();
    assert!(message.contains("omega"), "{message}");

    let mut sim = Simulation::new(&cavity(8, 8)).unwrap();
    assert!(sim.slice("temperature", Axis::Z, 0).is_err());
    assert!(sim.slice("ux", Axis::Z, 1).is_err());
    assert!(sim.diagnostic("nope").is_err());
    assert!(sim.write_vtk("/no/such/directory/out.vtk").is_err());
}

#[test]
fn simulations_move_between_threads() {
    let mut sim = Simulation::new(&cavity(16, 16)).unwrap();
    let sim = std::thread::spawn(move || sim.run(10).map(|()| sim)).join().unwrap().unwrap();
    assert_eq!(sim.steps(), 10);
}

#[test]
fn unavailable_backends_are_refused() {
    for backend in [Backend::Cuda, Backend::OpenCl] {
        assert_eq!(Simulation::new(&sphere_tunnel(backend)).is_ok(), backend.is_available());
    }
}

#[test]
fn viscosity_round_trips() {
    assert!((viscosity(omega_for_viscosity(0.02)) - 0.02).abs() < 1e-15);
}
