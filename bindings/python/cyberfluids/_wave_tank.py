"""The 3D wave tank with a floating body (cf_wave_tank_* in the C ABI)."""

from __future__ import annotations

import ctypes
from collections.abc import Callable, Sequence
from dataclasses import dataclass

import numpy as np

_DOUBLE_P = ctypes.POINTER(ctypes.c_double)
_Vec3 = ctypes.c_double * 3
_FREE = {"x": 1, "y": 2, "z": 4, "rx": 8, "ry": 16, "rz": 32}


class _Config(ctypes.Structure):
    _fields_ = [
        ("size", _Vec3),
        ("depth", ctypes.c_double),
        ("dx", ctypes.c_double),
        ("dt", ctypes.c_double),
        ("density", ctypes.c_double),
        ("gravity", ctypes.c_double),
        ("viscosity", ctypes.c_double),
        ("smagorinsky", ctypes.c_double),
        ("viscosity_floor", ctypes.c_double),
        ("symmetry_y", ctypes.c_int),
    ]


class _Wave(ctypes.Structure):
    _fields_ = [(n, ctypes.c_double) for n in ("height", "period", "phase", "ramp")]


class _Body(ctypes.Structure):
    _fields_ = [
        ("mass", ctypes.c_double),
        ("inertia", _Vec3),
        ("position", _Vec3),
        ("free", ctypes.c_int),
    ]


class _BodyState(ctypes.Structure):
    _fields_ = [
        ("position", _Vec3),
        ("orientation", ctypes.c_double * 4),
        ("velocity", _Vec3),
        ("angular_velocity", _Vec3),
        ("force", _Vec3),
        ("torque", _Vec3),
    ]


_ForceCallback = ctypes.CFUNCTYPE(
    None, ctypes.c_double, ctypes.POINTER(_BodyState), _DOUBLE_P, _DOUBLE_P, ctypes.c_void_p
)


def _declare(lib: ctypes.CDLL) -> None:
    handle, text, real = ctypes.c_void_p, ctypes.c_char_p, ctypes.c_double
    signatures = {
        "config_init": (None, [ctypes.POINTER(_Config)]),
        "create": (handle, [ctypes.POINTER(_Config)]),
        "destroy": (None, [handle]),
        "set_wave": (ctypes.c_int, [handle, ctypes.POINTER(_Wave), ctypes.c_int, ctypes.c_int]),
        "set_irregular_waves": (
            ctypes.c_int, [handle, ctypes.POINTER(_Wave), ctypes.c_int, ctypes.c_int]),
        "set_zones": (ctypes.c_int, [handle, real, real, real]),
        "add_body_profile": (
            ctypes.c_int, [handle, _DOUBLE_P, ctypes.c_int, ctypes.POINTER(_Body)]),
        "add_body_mesh": (ctypes.c_int, [handle, text, ctypes.POINTER(_Body)]),
        "body_state": (ctypes.c_int, [handle, ctypes.POINTER(_BodyState)]),
        "set_external_force": (ctypes.c_int, [handle, _ForceCallback, ctypes.c_void_p]),
        "run": (ctypes.c_int, [handle, ctypes.c_int64]),
        "time": (real, [handle]),
        "dims": (None, [handle, ctypes.POINTER(ctypes.c_int64)]),
        "surface_height": (ctypes.c_int, [handle, _DOUBLE_P]),
        "water_mass": (real, [handle]),
        "warning": (text, [handle]),
        "write_vtk": (ctypes.c_int, [handle, text, _DOUBLE_P, _DOUBLE_P, ctypes.c_int]),
        "save_checkpoint": (ctypes.c_int, [handle, text]),
        "load_checkpoint": (ctypes.c_int, [handle, text]),
    }
    for name, (restype, argtypes) in signatures.items():
        function = getattr(lib, f"cf_wave_tank_{name}")
        function.restype, function.argtypes = restype, argtypes
    lib.cf_last_error.restype = text


@dataclass(frozen=True)
class BodyState:
    """The body at one moment, in SI units and tank axes."""

    time: float
    position: np.ndarray
    orientation: np.ndarray  #: unit quaternion (w, x, y, z)
    velocity: np.ndarray
    angular_velocity: np.ndarray
    force: np.ndarray  #: of the water in the last step, including buoyancy
    torque: np.ndarray


def _to_state(time: float, raw: _BodyState) -> BodyState:
    return BodyState(time, *(np.array(getattr(raw, name)) for name, _ in _BodyState._fields_))


class WaveTank:
    """A tank of water with waves and one floating or fixed body, in SI units.

    x runs along the waves and is 0 in the middle of the tank, y is 0 in the middle, and z
    is the height above the bed. With ``symmetry_y`` only the half y > 0 is simulated, and
    ``size[1]`` is the width of that half.

    Set waves, zones and the body first, then run.
    """

    _lib: ctypes.CDLL  # set by the package

    def __init__(self, size: Sequence[float], depth: float, dx: float, dt: float, *,
                 symmetry_y: bool = False, density: float = 1000.0, gravity: float = 9.81,
                 viscosity: float = 1e-6, smagorinsky: float = 0.12):
        config = _Config()
        self._lib.cf_wave_tank_config_init(ctypes.byref(config))
        config.size = _Vec3(*size)
        config.depth, config.dx, config.dt = depth, dx, dt
        config.density, config.gravity = density, gravity
        config.viscosity, config.smagorinsky = viscosity, smagorinsky
        config.symmetry_y = int(symmetry_y)
        self._h = self._lib.cf_wave_tank_create(ctypes.byref(config))
        if not self._h:
            raise ValueError(self._error())
        self.dt = dt
        self._callback = _ForceCallback()  # keeps the C function pointer alive
        self._callback_error: BaseException | None = None

    def set_waves(self, height: float, period: float, *, order: int = 2, phase: float = 0.0,
                  ramp: float = 0.0, developed: bool = False) -> None:
        """A regular wave. ``developed`` starts with the wave already in the whole tank."""
        wave = _Wave(height, period, phase, ramp)
        self._check(self._lib.cf_wave_tank_set_wave(self._h, wave, order, int(developed)))

    def set_irregular_waves(self, heights: Sequence[float], periods: Sequence[float],
                            phases: Sequence[float], *, ramp: float = 0.0,
                            developed: bool = False) -> None:
        """An irregular sea: the sum of linear waves."""
        waves = [_Wave(h, t, p, ramp) for h, t, p in zip(heights, periods, phases, strict=True)]
        self._check(self._lib.cf_wave_tank_set_irregular_waves(
            self._h, (_Wave * len(waves))(*waves), len(waves), int(developed)))

    def set_zones(self, ends: float, side: float = 0.0, rate: float = 4.0) -> None:
        """Lengths of the bands that make and absorb waves, and their pull per second."""
        self._check(self._lib.cf_wave_tank_set_zones(self._h, ends, side, rate))

    def add_body(self, *, mass: float, position: Sequence[float],
                 profile: Sequence[tuple[float, float]] | None = None, mesh: str | None = None,
                 inertia: Sequence[float] = (1.0, 1.0, 1.0), free: Sequence[str] = ()) -> None:
        """Add the body, given by a ``profile`` or a ``mesh`` file.

        ``profile`` lists (radius, height above the centre of mass) for a body of revolution.
        ``free`` names the free motions: "x", "y", "z", "rx", "ry", "rz".
        """
        if (profile is None) == (mesh is None):
            raise ValueError("give either a profile or a mesh")
        unknown = set(free) - _FREE.keys()
        if unknown:
            raise ValueError(f"unknown motions {sorted(unknown)}; choose from {list(_FREE)}")
        body = _Body(mass, _Vec3(*inertia), _Vec3(*position), sum(_FREE[f] for f in set(free)))
        if mesh is not None:
            self._check(self._lib.cf_wave_tank_add_body_mesh(self._h, mesh.encode(), body))
            return
        points = np.ascontiguousarray(profile, dtype=np.float64).reshape(-1, 2)
        self._check(self._lib.cf_wave_tank_add_body_profile(
            self._h, points.ctypes.data_as(_DOUBLE_P), len(points), body))

    def set_external_force(self, force: Callable[[BodyState], Sequence[float]] | None) -> None:
        """Call ``force(state)`` every step for the force on the body besides water and weight.

        It returns (fx, fy, fz), or (fx, fy, fz, tx, ty, tz) with torques about the centre of
        mass. An exception in it is raised by ``run``.
        """
        if force is None:
            self._callback = _ForceCallback()
        else:
            self._callback = _ForceCallback(self._wrap(force))
        self._check(self._lib.cf_wave_tank_set_external_force(self._h, self._callback, None))

    def _wrap(self, force):
        def call(time, state, out_force, out_torque, _user):
            if self._callback_error is not None:
                return
            try:
                values = [float(v) for v in force(_to_state(time, state.contents))]
                if len(values) not in (3, 6):
                    raise ValueError("the external force must have 3 or 6 values")
                for a, value in enumerate(values):
                    (out_force if a < 3 else out_torque)[a % 3] = value
            except BaseException as error:  # noqa: BLE001 - must not cross the C frames
                self._callback_error = error
        return call

    def run(self, seconds: float, record_every: float | None = None) -> list[BodyState]:
        """Run for ``seconds``. With ``record_every``, return the body at that interval."""
        total = round(seconds / self.dt)
        chunk = total if record_every is None else max(round(record_every / self.dt), 1)
        log = []
        while total > 0:
            steps = min(chunk, total)
            self._advance(steps)
            total -= steps
            if record_every is not None and steps == chunk:
                log.append(self.body)
        return log

    def _advance(self, steps: int) -> None:
        self._check(self._lib.cf_wave_tank_run(self._h, steps))
        if self._callback_error is not None:
            error, self._callback_error = self._callback_error, None
            raise error

    @property
    def time(self) -> float:
        return self._lib.cf_wave_tank_time(self._h)

    @property
    def shape(self) -> tuple[int, int, int]:
        """Number of cells along x, y and z."""
        n = (ctypes.c_int64 * 3)()
        self._lib.cf_wave_tank_dims(self._h, n)
        return tuple(n)

    @property
    def body(self) -> BodyState:
        state = _BodyState()
        self._check(self._lib.cf_wave_tank_body_state(self._h, ctypes.byref(state)))
        return _to_state(self.time, state)

    @property
    def water_mass(self) -> float:
        """Mass of water in the simulated part of the tank."""
        return self._lib.cf_wave_tank_water_mass(self._h)

    @property
    def warning(self) -> str:
        """A hint if the settings may give poor results, else an empty string."""
        return self._lib.cf_wave_tank_warning(self._h).decode()

    def surface_height(self) -> np.ndarray:
        """Height of the water above the bed, shape (nx, ny)."""
        out = np.empty(self.shape[:2], dtype=np.float64)
        self._check(self._lib.cf_wave_tank_surface_height(self._h, out.ctypes.data_as(_DOUBLE_P)))
        return out

    def write_vtk(self, path: str, *, low: Sequence[float] | None = None,
                  high: Sequence[float] | None = None, stride: int = 1) -> None:
        """Write fill, pressure, velocity and body for ParaView, between two corners."""
        corners = [None if c is None else _Vec3(*c) for c in (low, high)]
        self._check(self._lib.cf_wave_tank_write_vtk(self._h, path.encode(), *corners, stride))

    def save_checkpoint(self, path: str) -> None:
        self._check(self._lib.cf_wave_tank_save_checkpoint(self._h, path.encode()))

    def load_checkpoint(self, path: str) -> None:
        """Continue from a checkpoint of a tank that was set up the same way."""
        self._check(self._lib.cf_wave_tank_load_checkpoint(self._h, path.encode()))

    def _error(self) -> str:
        return self._lib.cf_last_error().decode()

    def _check(self, status: int) -> None:
        if status != 0:
            raise RuntimeError(self._error())

    def close(self) -> None:
        if getattr(self, "_h", None):
            self._lib.cf_wave_tank_destroy(self._h)
            self._h = None

    def __del__(self):
        self.close()

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()
