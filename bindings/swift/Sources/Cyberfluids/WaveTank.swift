// Swift wrapper over the wave tank C ABI (cf_wave_tank_*).

import CCyberfluids

/// Failure of a wave tank call, with the message of the library.
public struct WaveTankError: Error, CustomStringConvertible {
    public let description: String
}

/// Motions a body is free to make, along and about the tank's axes.
public struct FreeMotions: OptionSet, Sendable {
    public let rawValue: Int32
    public init(rawValue: Int32) { self.rawValue = rawValue }
    public static let x = FreeMotions(rawValue: 1)
    public static let y = FreeMotions(rawValue: 2)
    public static let z = FreeMotions(rawValue: 4)
    public static let rotationX = FreeMotions(rawValue: 8)
    public static let rotationY = FreeMotions(rawValue: 16)
    public static let rotationZ = FreeMotions(rawValue: 32)
}

/// The body at one moment, in SI units and tank axes.
public struct BodyState {
    public let position: SIMD3<Double>
    /// Unit quaternion (w, x, y, z).
    public let orientation: SIMD4<Double>
    public let velocity: SIMD3<Double>
    public let angularVelocity: SIMD3<Double>
    /// Force of the water in the last step, including buoyancy.
    public let force: SIMD3<Double>
    public let torque: SIMD3<Double>

    init(_ s: cf_body_state) {
        position = SIMD3(s.position.0, s.position.1, s.position.2)
        orientation = SIMD4(s.orientation.0, s.orientation.1, s.orientation.2, s.orientation.3)
        velocity = SIMD3(s.velocity.0, s.velocity.1, s.velocity.2)
        angularVelocity = SIMD3(s.angular_velocity.0, s.angular_velocity.1, s.angular_velocity.2)
        force = SIMD3(s.force.0, s.force.1, s.force.2)
        torque = SIMD3(s.torque.0, s.torque.1, s.torque.2)
    }
}

/// A tank of water with waves and one floating or fixed body, in SI units. x runs along the
/// waves and is 0 in the middle, y is 0 in the middle, z is the height above the bed. With
/// `symmetryY` only the half y > 0 is simulated. Set waves, zones and the body, then run.
public final class WaveTank {
    /// Force on the body besides water and weight, from the time and its state.
    public typealias ExternalForce = (Double, BodyState) -> SIMD3<Double>

    private let handle: OpaquePointer
    private var externalForce: ExternalForce?
    public let timeStep: Double

    public init(size: SIMD3<Double>, depth: Double, dx: Double, dt: Double,
                symmetryY: Bool = false, density: Double = 1000) throws {
        var config = cf_wave_tank_config()
        cf_wave_tank_config_init(&config)
        config.size = (size.x, size.y, size.z)
        config.depth = depth
        config.dx = dx
        config.dt = dt
        config.density = density
        config.symmetry_y = symmetryY ? 1 : 0
        guard let h = cf_wave_tank_create(&config) else { throw WaveTank.lastError() }
        handle = h
        timeStep = dt
    }

    deinit { cf_wave_tank_destroy(handle) }

    private static func lastError() -> WaveTankError {
        WaveTankError(description: String(cString: cf_last_error()))
    }
    private func check(_ status: Int32) throws {
        if status != 0 { throw WaveTank.lastError() }
    }

    /// A regular wave. `developed` starts with the wave already in the whole tank.
    public func setWaves(height: Double, period: Double, order: Int = 2, phase: Double = 0,
                         ramp: Double = 0, developed: Bool = false) throws {
        var wave = cf_wave(height: height, period: period, phase: phase, ramp: ramp)
        try check(cf_wave_tank_set_wave(handle, &wave, Int32(order), developed ? 1 : 0))
    }

    /// Lengths of the bands that make and absorb waves, and their pull per second.
    public func setZones(ends: Double, side: Double = 0, rate: Double = 4) throws {
        try check(cf_wave_tank_set_zones(handle, ends, side, rate))
    }

    /// A body of revolution. `profile` lists (radius, height above the centre of mass).
    public func addBody(profile: [SIMD2<Double>], mass: Double, position: SIMD3<Double>,
                        inertia: SIMD3<Double> = SIMD3(1, 1, 1), free: FreeMotions = []) throws {
        var body = WaveTank.body(mass, position, inertia, free)
        let points = profile.flatMap { [$0.x, $0.y] }
        try check(cf_wave_tank_add_body_profile(handle, points, Int32(profile.count), &body))
    }

    /// A body from a mesh file in metres. Needs a library with geometry support.
    public func addBody(mesh path: String, mass: Double, position: SIMD3<Double>,
                        inertia: SIMD3<Double> = SIMD3(1, 1, 1), free: FreeMotions = []) throws {
        var body = WaveTank.body(mass, position, inertia, free)
        try check(cf_wave_tank_add_body_mesh(handle, path, &body))
    }

    private static func body(_ mass: Double, _ position: SIMD3<Double>, _ inertia: SIMD3<Double>,
                             _ free: FreeMotions) -> cf_body {
        var body = cf_body()
        body.mass = mass
        body.position = (position.x, position.y, position.z)
        body.inertia = (inertia.x, inertia.y, inertia.z)
        body.free = free.rawValue
        return body
    }

    /// Called once per step. Pass nil to remove it.
    public func setExternalForce(_ force: ExternalForce?) throws {
        externalForce = force
        guard force != nil else {
            try check(cf_wave_tank_set_external_force(handle, nil, nil))
            return
        }
        let user = Unmanaged.passUnretained(self).toOpaque()
        try check(cf_wave_tank_set_external_force(handle, { time, state, force, _, user in
            guard let user, let state, let force else { return }
            let tank = Unmanaged<WaveTank>.fromOpaque(user).takeUnretainedValue()
            guard let f = tank.externalForce?(time, BodyState(state.pointee)) else { return }
            force[0] = f.x
            force[1] = f.y
            force[2] = f.z
        }, user))
    }

    public func run(seconds: Double) throws {
        try check(cf_wave_tank_run(handle, Int64((seconds / timeStep).rounded())))
    }

    public var time: Double { cf_wave_tank_time(handle) }

    /// Number of cells along x, y and z.
    public var shape: (nx: Int, ny: Int, nz: Int) {
        var n: [Int64] = [0, 0, 0]
        cf_wave_tank_dims(handle, &n)
        return (Int(n[0]), Int(n[1]), Int(n[2]))
    }

    public func bodyState() throws -> BodyState {
        var state = cf_body_state()
        try check(cf_wave_tank_body_state(handle, &state))
        return BodyState(state)
    }

    /// Height of the water above the bed, value(x, y) at [x*ny + y].
    public func surfaceHeight() throws -> [Double] {
        var out = [Double](repeating: 0, count: shape.nx * shape.ny)
        try check(cf_wave_tank_surface_height(handle, &out))
        return out
    }

    /// Write fill level, pressure, velocity and body for ParaView, every `stride` cells.
    public func writeVTK(_ path: String, stride: Int = 1) throws {
        try check(cf_wave_tank_write_vtk(handle, path, nil, nil, Int32(stride)))
    }

    public func saveCheckpoint(_ path: String) throws {
        try check(cf_wave_tank_save_checkpoint(handle, path))
    }

    /// Continue from a checkpoint of a tank that was set up the same way.
    public func loadCheckpoint(_ path: String) throws {
        try check(cf_wave_tank_load_checkpoint(handle, path))
    }
}
