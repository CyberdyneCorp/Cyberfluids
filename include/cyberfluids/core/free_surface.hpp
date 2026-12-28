#pragma once

#include <array>
#include <cstdint>

#include "cyberfluids/core/fields.hpp"
#include "cyberfluids/core/flags.hpp"

namespace cyberfluids {

/// Where the liquid is, for single-phase free-surface flow: the kind of each cell, the
/// mass of liquid in it, and the fraction of it that is filled (mass / density).
/// Interface cells separate Fluid from Gas; the two never touch. See
/// openspec/specs/physical-models/spec.md.
template <class T>
struct FreeSurface {
    FreeSurface(std::int64_t nx, std::int64_t ny, std::int64_t nz)
        : flags(nx, ny, nz), mass(nx, ny, nz), fill(nx, ny, nz) {}

    FlagField flags;
    ScalarField<T, 3> mass;
    ScalarField<T, 3> fill;
    /// Mass left over by cells that had no interface neighbour to give it to. It is
    /// spread over the whole surface in the next step.
    T unassigned = T(0);
    /// Water that moving bodies displaced but the surface has not received yet (negative if
    /// it received too much). It is released a little every step: a body covers whole cells
    /// at once, and handing over their water immediately would shake the surface.
    T displaced = T(0);
};

}  // namespace cyberfluids
