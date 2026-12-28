# Swift

A Swift package for macOS in `bindings/swift`, covering the 2D cavity and the wind tunnel. Build the
library first, then tell Swift where to find it:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --target cyberfluids_c -j
swift run --package-path bindings/swift \
  -Xcc -I"$PWD/include" \
  -Xlinker -L"$PWD/build" \
  -Xlinker -rpath -Xlinker "$PWD/build" \
  -Xlinker -rpath -Xlinker "$PWD/.deps/lib" \
  cavity-demo
```

```swift
import Cyberfluids

let cavity = Cavity2D(nx: 128, ny: 128, omega: 1.0 / 0.6, lidVelocity: 0.05)!
cavity.run(steps: 10_000)
let u = cavity.velocity()  // nx * ny * 2 values; component c at (x, y) is u[(x * ny + y) * 2 + c]
```

Initializers return `nil` when the arguments are invalid.

| `Cavity2D` | `WindTunnel` |
|---|---|
| `init?(nx:ny:omega:lidVelocity:)` | `init?(nx:ny:nz:omega:inflow:)`, `fromSTL(_:resolution:inflow:...)` |
| `run(steps:)`, `step()` | `run(steps:)`, `setSphere(cx:cy:cz:radius:)` |
| `velocity()`, `density()` | `velocity()`, `solid()`, `writeVTK(_:)` |
| | `omegaForReynolds(inflow:lChar:re:)`, `geometryAvailable()` |

`WaveTank` is a [wave tank](../models/wave-tank.md) in SI units. Its calls throw `WaveTankError`:
`init(size:depth:dx:dt:symmetryY:density:)`, `setWaves`, `setZones`, `addBody(profile:...)`,
`addBody(mesh:...)`, `setExternalForce`, `run(seconds:)`, `bodyState()`, `surfaceHeight()`,
`writeVTK(_:stride:)`, `saveCheckpoint(_:)` and `loadCheckpoint(_:)`.
