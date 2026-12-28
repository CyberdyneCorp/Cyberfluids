# Wave tank

A 3D tank with waves and a floating body, in SI units. It combines the [free surface](free-surface.md),
[waves](waves.md) and [floating bodies](floating-body.md).

## Example

A cylindrical buoy 2.5 m wide in waves 0.6 m high, held by a spring.

=== "Python"

    ```python
    import math
    import cyberfluids as cf

    depth, draft, radius, half_length = 5.0, 1.3, 1.25, 1.25
    mass = 1000 * math.pi * radius**2 * draft

    tank = cf.WaveTank(size=(20, 4, 7), depth=depth, dx=0.25, dt=0.002, symmetry_y=True)
    tank.set_waves(height=0.6, period=3, ramp=3)
    tank.set_zones(ends=6)
    tank.add_body(profile=[(radius, -half_length), (radius, half_length)], mass=mass,
                  position=(0, 0, depth - draft + half_length), free=("x", "z"))
    tank.set_external_force(lambda body: (-0.5 * mass * body.position[0], 0, 0))

    for body in tank.run(6, record_every=0.5):
        print(f"{body.time:4.1f} s  x {body.position[0]:+.2f} m  z {body.position[2]:.2f} m")
    ```

=== "C++"

    ```cpp
    #include <cstdio>
    #include <numbers>
    #include <cyberfluids/geometry/voxel_field.hpp>
    #include <cyberfluids/solver/wave_tank3d.hpp>

    int main() {
        using namespace cyberfluids;
        using physics::Dof;
        const double depth = 5, draft = 1.3, radius = 1.25, halfLength = 1.25;
        const double mass = 1000 * std::numbers::pi * radius * radius * draft;

        solver::WaveTank3D<> tank({.size = {20, 4, 7}, .depth = depth, .symmetryY = true},
                                  Units{.dx = 0.25, .dt = 0.002, .rho = 1000});
        tank.setWaves({.height = 0.6, .period = 3, .ramp = 3});
        tank.setRelaxationZones({.ends = 6});

        // The shape in metres about its centre of mass, sampled every half cell.
        const auto shape = geometry::voxelizeImplicit(
            33, 33, 33, 0.125, {-2, -2, -2}, geometry::Cylinder{2, {0, 0, 0}, radius, halfLength});
        tank.addBody(shape, {.mass = mass,
                             .position = {0, 0, depth - draft + halfLength},
                             .free = Dof::X | Dof::Z});
        tank.setExternalForce([=](double, const physics::RigidState& body) {
            return physics::Wrench{.force = {-0.5 * mass * body.position[0], 0, 0}};
        });

        for (const auto& r : tank.runFor(6, /*recordEvery=*/0.5))
            std::printf("%4.1f s  x %+.2f m  z %.2f m\n", r.time, r.body.position[0],
                        r.body.position[2]);
    }
    ```

## Coordinates

- **x** runs along the waves and is 0 in the middle of the tank.
- **y** is 0 in the middle. With `symmetry_y`, only the half `y > 0` is simulated: the width in `size`
  is then that of the half, and masses and forces are still those of the whole body.
- **z** is the height above the bed.

## Choosing the settings

| Setting | Advice |
|---|---|
| Cell size `dx` | at least 5 cells per wave height, 25 across the body |
| Time step `dt` | small enough that `warning` is empty; deep water needs smaller steps |
| End zones | half a wavelength to absorb a wave fully; a third is enough to make one |
| `ramp` | one wave period, when the tank starts at rest |
| `developed` | starts with the wave already in the whole tank, without a ramp |

The body must stay away from the walls and out of the zones: contact is not modelled.

## Body

- **Shape:** a `profile` of (radius, height) points for a body of revolution, or a `mesh` file in
  metres with the centre of mass at its origin. In C++, any signed-distance field in metres.
- **Weight** is added by the tank. The outside force is for springs, generators and moorings.
- **Motions** that are not free are held. With a symmetry plane, only `x`, `z` and `ry` may be free.

## Files

- `write_vtk(path, low=..., high=..., stride=...)` writes part of the tank, every few cells. Files are
  text, so use a box and a stride for large tanks.
- `save_checkpoint` and `load_checkpoint` store the whole state in a `.npz` file. Set up the tank
  exactly as before, load, and the run continues bit for bit.

## Limits

- One body, no contact, and no Rust binding or studio page yet.
- CPU only.
