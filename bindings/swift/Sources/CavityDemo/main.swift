// Swift binding smoke test: build and run a cavity from Swift, read the velocity
// field, and check the lid-driven flow is physical. Exits non-zero on failure.

import Cyberfluids
import Foundation

let n = 32
print("cyberfluids version: \(version())")

guard let cav = Cavity2D(nx: n, ny: n, omega: 1.0, lidVelocity: 0.1) else {
    print("swift smoke FAILED: could not create cavity")
    exit(1)
}
cav.run(steps: 3000)

let u = cav.velocity()
let rho = cav.density()
func ux(_ x: Int, _ y: Int) -> Double { u[(x * n + y) * 2 + 0] }

var maxSpeed = 0.0
for i in stride(from: 0, to: u.count, by: 2) {
    let s = (u[i] * u[i] + u[i + 1] * u[i + 1]).squareRoot()
    if s > maxSpeed { maxSpeed = s }
}
let rhoMin = rho.min() ?? 0
let rhoMax = rho.max() ?? 0
let uxTop = ux(n / 2, n - 2)
let uxBot = ux(n / 2, 1)

guard u.count == n * n * 2, maxSpeed < 0.3, rhoMin > 0.7, rhoMax < 1.3,
      uxTop > 0.0, uxTop > uxBot else {
    print("swift smoke FAILED: maxSpeed=\(maxSpeed) rho=[\(rhoMin),\(rhoMax)] uxTop=\(uxTop) uxBot=\(uxBot)")
    exit(1)
}

print(String(format: "swift smoke OK (max speed %.4f, ux_top %.4f)", maxSpeed, uxTop))

// Wave tank: a buoy in a small tank, with a mooring called back from the library.
do {
    let depth = 5.0, draft = 1.3, radius = 1.25
    let mass = 1000 * Double.pi * radius * radius * draft
    let tank = try WaveTank(size: SIMD3(10, 3, 7), depth: depth, dx: 0.25, dt: 0.002,
                            symmetryY: true)
    try tank.setWaves(height: 0.6, period: 3, developed: true)
    try tank.setZones(ends: 3)
    try tank.addBody(profile: [SIMD2(radius, -1.25), SIMD2(radius, 1.25)], mass: mass,
                     position: SIMD3(0, 0, depth - draft + 1.25), free: [.x, .z])
    var calls = 0
    try tank.setExternalForce { _, state in
        calls += 1
        return SIMD3(-0.5 * mass * state.position.x, 0, 0)
    }
    try tank.run(seconds: 0.1)
    let lift = try tank.bodyState().force.z / (9.81 * mass)
    let height = try tank.surfaceHeight()
    guard calls == 50, lift > 0.8, lift < 1.2, height.count == 40 * 12 else {
        print("swift wave tank FAILED: calls=\(calls) lift=\(lift) cells=\(height.count)")
        exit(1)
    }
    print(String(format: "swift wave tank OK (water carries %.3f of the weight)", lift))
} catch {
    print("swift wave tank FAILED: \(error)")
    exit(1)
}
