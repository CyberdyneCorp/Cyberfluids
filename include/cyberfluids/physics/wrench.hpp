#pragma once

#include <array>

namespace cyberfluids::physics {

/// A force and the torque it exerts about some reference point.
struct Wrench {
    std::array<double, 3> force{};
    std::array<double, 3> torque{};

    /// Add a force `f` acting at `arm` from the reference point.
    void add(const std::array<double, 3>& f, const std::array<double, 3>& arm) {
        for (int a = 0; a < 3; ++a) {
            const int b = (a + 1) % 3, c = (a + 2) % 3;
            force[a] += f[a];
            torque[a] += arm[b] * f[c] - arm[c] * f[b];
        }
    }
};

}  // namespace cyberfluids::physics
