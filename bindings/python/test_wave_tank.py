"""Test of the WaveTank Python binding on a small tank with a buoy."""

import math
import os
import sys
import tempfile

try:
    import numpy as np
except ImportError:
    print("SKIP wave_tank python test: numpy not installed")
    sys.exit(0)

import cyberfluids as cf

RADIUS, DRAFT, DEPTH = 1.25, 1.3, 5.0
MASS = 1000 * math.pi * RADIUS**2 * DRAFT
HEIGHT = DEPTH - DRAFT + 1.25
BUOY = [(RADIUS, -1.25), (RADIUS, 1.25)]
failures = 0


def check(cond, label):
    global failures
    if not cond:
        failures += 1
        print(f"FAIL: {label}")


def raises(error, call):
    try:
        call()
    except error:
        return True
    return False


def make_tank(free=("x", "z")):
    tank = cf.WaveTank(size=(10, 3, 7), depth=DEPTH, dx=0.25, dt=0.002, symmetry_y=True)
    tank.set_waves(height=0.6, period=3, developed=True)
    tank.set_zones(ends=3)
    tank.add_body(profile=BUOY, mass=MASS, position=(0, 0, HEIGHT), free=free)
    return tank


with make_tank() as tank, tempfile.TemporaryDirectory() as folder:
    seen = []

    def mooring(state):
        seen.append(state.time)
        return (-0.5 * MASS * state.position[0], 0, 0)

    tank.set_external_force(mooring)
    log = tank.run(0.2, record_every=0.05)
    check(len(log) == 4, f"{len(log)} records instead of 4")
    check(len(seen) == 100, f"force called {len(seen)} times instead of 100")
    check(abs(log[-1].time - 0.2) < 1e-9, "time of the last record")
    check(0.8 < log[-1].force[2] / (9.81 * MASS) < 1.2, "vertical force is not near the weight")

    height = tank.surface_height()
    check(height.shape == tank.shape[:2] == (40, 12), f"surface shape {height.shape}")
    check(0.1 < np.ptp(height[:, -1]) < 1.0, "there is no wave")
    check(tank.water_mass > 0 and tank.warning == "", "mass or warning")

    path = os.path.join(folder, "tank.npz")
    tank.save_checkpoint(path)
    check(np.load(path)["populations"].shape == (19, 40 * 12 * 28), "checkpoint layout")
    tank.run(0.05)
    other = make_tank()
    other.set_external_force(mooring)
    other.load_checkpoint(path)
    other.run(0.05)
    check(np.array_equal(tank.surface_height(), other.surface_height()), "restart differs")

    vtk = os.path.join(folder, "tank.vtk")
    tank.write_vtk(vtk, low=(-1, 0, 3), stride=2)
    with open(vtk) as file:
        check("STRUCTURED_POINTS" in file.read(200), "VTK header")

    tank.set_external_force(lambda state: 1 / 0)
    check(raises(ZeroDivisionError, lambda: tank.run(0.01)), "error in the callback is lost")
    tank.set_external_force(None)
    tank.run(0.01)
    check(raises(RuntimeError, lambda: tank.set_waves(1, 3)), "waves changed after the start")

check(raises(ValueError, lambda: cf.WaveTank((4, 4, 4), depth=5, dx=0.25, dt=0.002)), "depth")
check(raises(ValueError, lambda: make_tank(free=("up",))), "unknown motion")
check(raises(RuntimeError, lambda: make_tank(free=("y",))), "motion across the symmetry plane")

print("wave_tank python: " + ("OK" if failures == 0 else f"{failures} failures"))
sys.exit(failures)
