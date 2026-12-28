#pragma once

#include <array>
#include <cstdint>

#include "cyberfluids/boundary/free_slip.hpp"
#include "cyberfluids/core/descriptor.hpp"

namespace cyberfluids::boundary {

/// What happens at one side of a box-shaped domain.
enum class Side {
    NoSlip,    ///< wall, halfway between cells
    FreeSlip,  ///< frictionless wall or symmetry plane, halfway between cells
    Periodic,  ///< continues at the opposite side; set it on both
};

/// A 3D box of cells (z fastest) and the rule at each of its six sides.
struct Domain {
    std::array<std::int64_t, 3> extent{};
    std::array<Side, 3> low{};   ///< sides at x = 0, y = 0, z = 0
    std::array<Side, 3> high{};  ///< the opposite sides

    std::int64_t ncells() const { return extent[0] * extent[1] * extent[2]; }
    std::int64_t index(std::int64_t x, std::int64_t y, std::int64_t z) const {
        return (x * extent[1] + y) * extent[2] + z;
    }
    std::array<std::int64_t, 3> position(std::int64_t c) const {
        return {c / (extent[1] * extent[2]), (c / extent[2]) % extent[1], c % extent[2]};
    }
};

/// The far end of a link.
struct LinkEnd {
    std::int64_t cell;  ///< cell index, or -1 if a no-slip side is in the way
    int direction;      ///< the population's direction there, mirrored by free-slip sides
};

/// Where population `i` arriving at `p` comes from.
template <LatticeDescriptor Descriptor>
LinkEnd pullSource(const Domain& domain, const std::array<std::int64_t, 3>& p, int i) {
    std::array<std::int64_t, 3> s{p[0] - Descriptor::c[i][0], p[1] - Descriptor::c[i][1],
                                  p[2] - Descriptor::c[i][2]};
    int direction = i;
    for (int a = 0; a < 3; ++a) {
        const std::int64_t n = domain.extent[a];
        if (s[a] >= 0 && s[a] < n) continue;
        const Side side = s[a] < 0 ? domain.low[a] : domain.high[a];
        if (side == Side::NoSlip) return {-1, i};
        if (side == Side::Periodic)
            s[a] += s[a] < 0 ? n : -n;
        else
            reflectFreeSlip<Descriptor>(a, n, s[a], direction);
    }
    return {domain.index(s[0], s[1], s[2]), direction};
}

/// The links of one cell. Same result as `pullSource`, but faster away from the sides, where
/// every link ends at a fixed distance in memory.
template <LatticeDescriptor Descriptor>
class CellLinks {
public:
    CellLinks(const Domain& domain, std::int64_t c)
        : domain_(domain), cell_(c), position_(domain.position(c)) {
        for (int a = 0; a < 3; ++a)
            interior_ = interior_ && position_[a] > 0 && position_[a] < domain.extent[a] - 1;
    }
    /// Where population `i` arriving at the cell comes from.
    LinkEnd source(int i) const {
        const auto& c = Descriptor::c[i];
        if (interior_) return {cell_ - domain_.index(c[0], c[1], c[2]), i};
        return pullSource<Descriptor>(domain_, position_, i);
    }

private:
    const Domain& domain_;
    std::int64_t cell_;
    std::array<std::int64_t, 3> position_;
    bool interior_ = true;
};

}  // namespace cyberfluids::boundary
