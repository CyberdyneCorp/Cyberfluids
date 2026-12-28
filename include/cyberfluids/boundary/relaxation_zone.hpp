#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "cyberfluids/boundary/domain_sides.hpp"
#include "cyberfluids/core/flags.hpp"

namespace cyberfluids::boundary {

/// Bands along open sides of a tank in which the water is pulled towards a given wave every
/// step, after Jacobsen et al. (2012). The band makes that wave and absorbs any other.
class RelaxationZones {
public:
    struct Band {
        int axis;        ///< 0 for x, 1 for y
        bool atHighEnd;  ///< along the far side instead of the side at 0
        double length;   ///< in cells
    };
    /// `rate` is the pull at the outer edge, per step. It falls to 0 at the inner edge.
    RelaxationZones(const Domain& domain, const std::vector<Band>& bands, double rate)
        : domain_(domain), weight_(static_cast<std::size_t>(domain.extent[0] * domain.extent[1])) {
        for (std::int64_t x = 0; x < domain.extent[0]; ++x)
            for (std::int64_t y = 0; y < domain.extent[1]; ++y) {
                double depth = 0;
                for (const Band& band : bands) depth = std::max(depth, depthInside(band, x, y));
                // The outermost cells are set to the wave outright. The side is a wall, and
                // without this it would stop the flow that the wave needs there.
                const bool edge = std::any_of(bands.begin(), bands.end(), [&](const Band& band) {
                    return distanceFromSide(band, x, y) < 1;
                });
                weight_[x * domain.extent[1] + y] =
                    edge ? 1 : 1 - std::exp(-rate * std::pow(depth, 2.5));
            }
    }

    /// Share of the way to the target covered in one step, between 0 and 1.
    double weight(std::int64_t x, std::int64_t y) const {
        return weight_[x * domain_.extent[1] + y];
    }

    /// Pull `flow` towards `wave` at time `time`. The wave is in cells and steps, with x = 0
    /// at the side of the tank and `stillLevel` the height of still water above the floor.
    template <class Flow, class Wave>
    void apply(Flow& flow, const Wave& wave, double stillLevel, double time) const {
        const std::int64_t ny = domain_.extent[1];
        Flow::BackendType::forEachIndex(domain_.extent[0] * ny, [&](std::int64_t column) {
            const std::int64_t x = column / ny, y = column % ny;
            if (weight_[column] > 0) applyToColumn(flow, wave, x, y, stillLevel, time);
        });
    }

private:
    double distanceFromSide(const Band& band, std::int64_t x, std::int64_t y) const {
        const double centre = static_cast<double>(band.axis == 0 ? x : y) + 0.5;
        return band.atHighEnd ? static_cast<double>(domain_.extent[band.axis]) - centre : centre;
    }
    /// 0 at the inner edge of the band and outside it, 1 at the side of the tank.
    double depthInside(const Band& band, std::int64_t x, std::int64_t y) const {
        return std::max(0.0, 1 - distanceFromSide(band, x, y) / band.length);
    }

    template <class Flow, class Wave>
    void applyToColumn(Flow& flow, const Wave& wave, std::int64_t x, std::int64_t y,
                       double stillLevel, double time) const {
        const double weight = weight_[x * domain_.extent[1] + y];
        const double centre = static_cast<double>(x) + 0.5;
        int interfaces = 0;
        for (std::int64_t z = 0; z < domain_.extent[2]; ++z) {
            const std::int64_t c = domain_.index(x, y, z);
            if (!isWet(flow.surface().flags[c])) continue;
            interfaces += flow.surface().flags[c] == CellFlag::Interface;
            const auto target = wave.at(centre, static_cast<double>(z) + 0.5 - stillLevel, time);
            flow.relax(c, weight, 1 + 3 * std::max(0.0, target.pressure), {target.u, 0, target.w});
        }
        if (interfaces == 0) return;
        // Move the surface by adding water to, or taking it from, the interface cells. The
        // next step converts those that become full or empty.
        const double missing =
            stillLevel + wave.elevation(centre, time) - flow.columnHeight(x, y);
        for (std::int64_t z = 0; z < domain_.extent[2]; ++z) {
            const std::int64_t c = domain_.index(x, y, z);
            if (flow.surface().flags[c] == CellFlag::Interface)
                flow.addWater(c, weight * missing / interfaces);
        }
    }

    Domain domain_;
    std::vector<double> weight_;
};

}  // namespace cyberfluids::boundary
