/// Dam break against a stored Palabos run (tests/oracle/dam_break_palabos.csv, written by
/// tests/oracle/palabos/dam_break_oracle.cpp; keep the parameters in sync).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "cyberfluids/core/descriptors.hpp"
#include "cyberfluids/dynamics/smagorinsky.hpp"
#include "cyberfluids/timestep/free_surface.hpp"
#include "testing.hpp"

using namespace cyberfluids;
using boundary::Side;
using D = descriptors::D3Q19;
using Water = SmagorinskyMRTdynamics3D<double, D>;

namespace {

struct Sample {
    int step;
    double front, height;
};

std::vector<Sample> readReference() {
    std::ifstream file(CYBERFLUIDS_ORACLE_DAM_BREAK);
    std::string header;
    std::getline(file, header);
    std::vector<Sample> samples;
    char comma;
    for (Sample s; file >> s.step >> comma >> s.front >> comma >> s.height;) samples.push_back(s);
    return samples;
}

}  // namespace

int main() {
    const auto reference = readReference();
    CF_CHECK(reference.size() == 15);

    const int column = 80, length = 5 * column;
    const double gravity = 2.5e-5, viscosity = 0.04;
    // No turbulence model: both codes solve the same laminar flow.
    FreeSurfaceFlow<Water, D> flow(
        {{length, 1, column + 24},
         {Side::NoSlip, Side::Periodic, Side::NoSlip},
         {Side::NoSlip, Side::Periodic, Side::NoSlip}},
        Water(1 / (3 * viscosity + 0.5), {0, 0, -gravity}, 0.0));
    // Palabos starts with a half-full layer around the liquid.
    flow.initialize(
        [&](auto x, auto, auto z) {
            if (x < column && z < column) return 1.0;
            return x <= column && z <= column ? 0.5 : 0.0;
        },
        [](auto, auto, auto) { return 1.0; },
        [](auto, auto, auto) { return std::array<double, 3>{}; });

    double worstFront = 0, worstHeight = 0;
    int step = 0;
    for (const Sample& expected : reference) {
        for (; step < expected.step; ++step) flow.step();
        double front = 0;
        for (std::int64_t x = 0; x < length; ++x)
            if (isWet(flow.surface().flags(x, 0, 0)))
                front = (double(x) + std::clamp(flow.surface().fill(x, 0, 0), 0.0, 1.0)) / column;
        const double height = flow.columnHeight(column / 2, 0) / column;
        std::printf("step %4d: front %.3f, Palabos %.3f; height %.3f, Palabos %.3f\n", step, front,
                    expected.front, height, expected.height);
        worstFront = std::max(worstFront, std::fabs(front / expected.front - 1));
        worstHeight = std::max(worstHeight, std::fabs(height / expected.height - 1));
    }
    std::printf("dam break against Palabos: front within %.1f%%, height within %.1f%%\n",
                100 * worstFront, 100 * worstHeight);
    CF_CHECK(worstFront < 0.05);
    CF_CHECK(worstHeight < 0.05);
    if (cftest::failures == 0) std::printf("oracle_dam_break: all checks passed\n");
    return cftest::failures;
}
