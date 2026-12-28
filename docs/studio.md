# Studio

Cyberfluids Studio is a desktop application for trying out the engine. Pick a scenario, change its
parameters, watch it run and compare it with known solutions. It is written in Rust with
[GPUI](https://www.gpui.rs) and uses the same library as your own programs.

![Convection in Cyberfluids Studio](images/studio/convection.webp)

## Install and start

You need the [build requirements of the library](getting-started.md) and
[Rust](https://rustup.rs) 1.92 or newer. On Debian or Ubuntu, also install:

```bash
sudo apt install pkg-config libfontconfig-dev libfreetype-dev \
    libxcb1-dev libxkbcommon-dev libxkbcommon-x11-dev
```

Then, from the repository:

```bash
just studio
```

This builds the library and starts the studio. The first build takes several minutes. Without `just`
(on Linux with GCC, add the TBB flags from [Getting started](getting-started.md#prerequisites)):

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target cyberfluids_c -j
cargo run --release --manifest-path gui/Cargo.toml
```

What the library was built with decides what the studio offers. Add `-DCYBERFLUIDS_GEOMETRY=ON` to
[load STL files](models/wind-tunnel.md#importing-a-mesh), and `-DCYBERFLUIDS_OPENCL=ON` or `-DCYBERFLUIDS_CUDA=ON` to run wind tunnels on a GPU
(with `just`: `just studio -DCYBERFLUIDS_GEOMETRY=ON`). Options that are missing are greyed out. To
use a library from another folder, set `CYBERFLUIDS_LIB_DIR` when building.

## Simulate

**Left: the setup.** Choose a scenario and move the sliders. The simulation restarts when you release
a slider. The studio derives the relaxation rate from your choices and warns when it comes close to
the stability limit. Some scenarios have more options: the collision model for the 2D cavity, and the
obstacle and backend for the wind tunnel.

**Centre: the field.** *Run* runs until paused; *+1* and *+100* advance by that many steps. Choose the
field, its colours and whether to show velocity arrows. Point at the field to read values. For 3D
scenarios, choose the direction and position of the slice.

**Right: the numbers.** Click a diagnostic to plot it over time. *Profile* shows values along a line
through the domain, with the reference solution where there is one.

**Files** saves the field as an image, all fields as [VTK](output.md), or a checkpoint to continue
later.

The button at the top right switches between the dark and light themes.

![The studio in its light theme](images/studio/light.webp)

| Scenario | Try this |
|---|---|
| Lid-driven cavity | Raise the Reynolds number and watch the vortex move to the centre. Compare collision models. |
| Lid-driven cavity 3D | Move the slice towards a side wall. |
| Channel flow | Watch the profile approach the parabola. |
| Wind tunnel | Load an STL file, or switch to OpenCL and compare the speed. |
| Thermal convection | Set the Rayleigh number below 1708: the motion dies out. |
| Phase separation | Set *G* above -4: nothing separates. |
| Droplet | Show the pressure, and compare the inside for two radii. |
| Oil and water | Set *G* to 1.2: the fluids stay mixed. |
| Porous medium | Compare *mean flux* with *Darcy flux*. |

If a simulation diverges, the studio stops it and says so. See
[When it goes wrong](parameters.md#when-it-goes-wrong).

## Validate

The *Validate* page runs 14 checks that cover every solver and backend, and shows each measured value
with its limit. Checks that your library or machine cannot run are skipped with the reason.

![The validation page](images/studio/validation.webp)

The same checks run without a window, for scripts and CI. The exit status is 1 if any check fails.

```bash
just check-physics                                          # all checks
cargo run --release --manifest-path gui/Cargo.toml -- --check porous   # those matching a name
```

| Check | Compared with |
|---|---|
| Cavity 2D, Cavity 3D | Velocity profiles computed with [Palabos](oracle-validation.md) |
| Collision models | Each other: TRT, MRT and regularized against BGK |
| Channel flow | The analytic parabola; conservation of mass |
| Porous medium | Darcy's law, for three solid fractions |
| Thermal convection | Rest below the critical Rayleigh number, rolls above |
| Phase separation, Oil and water | Separation above the critical coupling, none below; conservation of mass |
| Surface tension | Laplace's law: the same tension for two radii |
| Wind tunnel | Rest inside the obstacle, a wake behind it, free flow ahead |
| Checkpoint | An uninterrupted run, bit for bit |
| STL import | The volume of the mesh |
| CUDA, OpenCL | The same run on the CPU |
