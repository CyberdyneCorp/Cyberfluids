#pragma once

#include <array>
#include <cstdint>

#include "cyberfluids/core/descriptor.hpp"

namespace cyberfluids::boundary {

namespace detail {
template <LatticeDescriptor Descriptor>
constexpr int findMirror(int i, int axis) {
    for (int j = 0; j < Descriptor::q; ++j) {
        bool match = true;
        for (int a = 0; a < Descriptor::d; ++a)
            match &= Descriptor::c[j][a] == (a == axis ? -1 : 1) * Descriptor::c[i][a];
        if (match) return j;
    }
    return -1;
}

template <LatticeDescriptor Descriptor>
constexpr auto makeMirrorTable() {
    std::array<std::array<int, Descriptor::q>, Descriptor::d> table{};
    for (int a = 0; a < Descriptor::d; ++a)
        for (int i = 0; i < Descriptor::q; ++i) table[a][i] = findMirror<Descriptor>(i, a);
    return table;
}
}  // namespace detail

/// `mirror<D>[axis][i]` is the direction `c_i` with its `axis` component negated.
template <LatticeDescriptor Descriptor>
inline constexpr auto mirror = detail::makeMirrorTable<Descriptor>();

/// Free-slip (symmetry) planes at both ends of `axis`, halfway between cells.
///
/// Call it while pulling population `i` from source coordinate `s`. If the source
/// lies outside `[0, n)`, both are replaced by their mirror images, which is what a
/// mirrored domain would hold there. Call it once per free-slip axis: edges and
/// corners then need no special case. See
/// openspec/specs/boundary-conditions/spec.md.
template <LatticeDescriptor Descriptor>
constexpr void reflectFreeSlip(int axis, std::int64_t n, std::int64_t& s, int& i) {
    if (s >= 0 && s < n) return;
    s = s < 0 ? -1 - s : 2 * n - 1 - s;
    i = mirror<Descriptor>[axis][i];
}

}  // namespace cyberfluids::boundary
