# Wind tunnel

Flow past an obstacle in an open 3D domain. Fluid enters at uniform speed along *x*, passes a sphere
or an imported mesh, and leaves at the far end.

![Flow past a sphere](../images/studio/wind-tunnel.webp)

=== "Python"

    ```python
    import cyberfluids as cf

    diameter, inflow = 12, 0.05
    omega = cf.WindTunnel.omega_for_reynolds(u_in=inflow, l_char=diameter, re=50)

    tunnel = cf.WindTunnel(64, 36, 36, omega=omega, u_in=inflow)
    tunnel.set_sphere(18, 18, 18, diameter / 2)
    tunnel.run(500)
    tunnel.write_vtk("sphere.vtk")
    ```

=== "C++"

    ```cpp
    #include <cyberfluids/solver/wind_tunnel3d.hpp>

    int main() {
        using Tunnel = cyberfluids::solver::WindTunnel3D<>;
        const double diameter = 12, inflow = 0.05;

        Tunnel tunnel(64, 36, 36, Tunnel::omegaForReynolds(inflow, diameter, /*re=*/50), inflow);
        tunnel.setObstacleSphere(18, 18, 18, diameter / 2);
        tunnel.run(500);
        tunnel.writeVtk("sphere.vtk");
    }
    ```

=== "Rust"

    ```rust
    use cyberfluids::{Backend, Obstacle, Setup, Simulation, omega_for_viscosity};

    fn main() -> Result<(), cyberfluids::Error> {
        let (diameter, inflow, reynolds) = (12.0, 0.05, 50.0);
        let mut tunnel = Simulation::new(&Setup::WindTunnel {
            omega: omega_for_viscosity(inflow * diameter / reynolds),
            inflow,
            obstacle: Obstacle::Sphere {
                dims: [64, 36, 36],
                center: [18.0; 3],
                radius: diameter / 2.0,
            },
            backend: Backend::Cpu,
        })?;
        tunnel.run(500)?;
        tunnel.write_vtk("sphere.vtk")
    }
    ```

## Importing a mesh

STL and OBJ files need a library built with `-DCYBERFLUIDS_GEOMETRY=ON`, which uses
[CyberMeshGenerator](https://github.com/CyberdyneCorp/CyberMeshGenerator). Clone it next to this
repository, or point `CYBERFLUIDS_CMG_DIR` at your copy:

```bash
git clone --branch v0.5.0 https://github.com/CyberdyneCorp/CyberMeshGenerator.git ../CyberMeshGenerator
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCYBERFLUIDS_GEOMETRY=ON
```

The mesh is converted to
solid cells, with `resolution` cells along its longest side. The mesh must be closed, and is not
rotated: it should face the flow along *x*.

In C++, `geometry::loadAndVoxelize` also accepts the cell size itself, as in
`loadAndVoxelize("hull.stl", {.spacing = 0.1})`, and `geometry::voxelizeImplicit` builds spheres, slabs,
cylinders and bodies of revolution without a mesh file.

```python
import cyberfluids as cf

if cf.has_geometry():
    omega = cf.WindTunnel.omega_for_reynolds(u_in=0.05, l_char=48, re=100)
    tunnel = cf.WindTunnel.from_stl("car.stl", resolution=48, u_in=0.05, omega=omega)
    tunnel.run(15_000)
    tunnel.write_vtk("car.vtk")
```

The bundled example does this from the command line:

```bash
python examples/wind_tunnel.py --stl car.stl --resolution 48 --out car.vtk
```

![Flow past an imported car model, rendered in ParaView](../images/wind_tunnel_oldcar.png)

## Domain size

The sides are held at the inflow speed, so an obstacle that fills too much of the cross-section
speeds up the flow around it. Leave at least one obstacle size on each side, and two or three
behind it for the wake.

## Wind profiles and gusts

In C++, `setInflow` replaces the uniform inflow by a function of position and step number:

```cpp
#include <array>
#include <cstdint>
#include <cstdio>
#include <cyberfluids/solver/wind_tunnel3d.hpp>

int main() {
    cyberfluids::solver::WindTunnel3D<> tunnel(24, 8, 16, /*omega=*/1.5, /*uIn=*/0.05);
    tunnel.setInflow([](auto, auto, std::int64_t z, std::int64_t) {
        return std::array<double, 3>{0.02 + 0.002 * double(z), 0, 0};
    });
    tunnel.run(1000);
    std::printf("%.3f near the floor, %.3f near the top\n", tunnel.velocity(12, 4, 2)[0],
                tunnel.velocity(12, 4, 13)[0]);
}
```

It applies to the inlet and the four sides. The function is called from several threads.

## Drag and lift

In C++, `obstacleForce()` returns the force on the obstacle during the last step, in lattice units:

```cpp
#include <cstdio>
#include <cyberfluids/solver/wind_tunnel3d.hpp>

int main() {
    using Tunnel = cyberfluids::solver::WindTunnel3D<>;
    const double diameter = 12, inflow = 0.05;
    Tunnel tunnel(64, 36, 36, Tunnel::omegaForReynolds(inflow, diameter, /*re=*/50), inflow);
    tunnel.setObstacleSphere(18, 18, 18, diameter / 2);
    tunnel.run(1'000);

    const auto wrench = tunnel.obstacleForce(/*about=*/{18, 18, 18});
    const double area = 3.14159 / 4 * diameter * diameter;
    const double scale = 0.5 * inflow * inflow * area;
    std::printf("drag %.3f, lift %.3f\n", wrench.force[0] / scale, wrench.force[2] / scale);
}
```

`wrench.torque` is the torque about the given point. The force is exact once the flow is steady. Drag
converges slowly with resolution: at Re = 100 a sphere needs about 12 cells across to come within 5%,
in a domain 16 diameters wide. Narrow tunnels like this one add drag of their own.

## Running on a GPU

The wind tunnel also runs on [CUDA and OpenCL](../backends.md), in single precision. From Rust and C,
choose the backend when creating the simulation. From C++, use `WindTunnelCuda` or
`WindTunnelOpenCL`. Python and Swift run on the CPU.

**Validation.** Tests check that the fluid is at rest inside the obstacle, that a wake forms behind
it and that the flow bends around it. GPU results agree with the CPU to about 1e-5 of the inflow
speed.
