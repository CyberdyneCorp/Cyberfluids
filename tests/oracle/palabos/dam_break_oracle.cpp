// Palabos oracle generator for the Cyberfluids dam break.
// A square column of liquid at rest against one wall of a channel is released. No-slip
// walls at both ends, the floor and the ceiling; periodic across. Writes the front position
// along the floor and the height of liquid half a column width from the wall, both in units
// of the column width.
// Keep the parameters in sync with tests/test_oracle_dam_break.cpp.

#include <algorithm>
#include <cmath>
#include <fstream>

#include "palabos3D.h"
#include "palabos3D.hh"

using namespace plb;

typedef double T;
#define DESCRIPTOR descriptors::ForcedD3Q19Descriptor

static const plint column = 80;           // width and height of the column, in cells
static const plint length = 5 * column;   // channel length
static const plint height = column + 24;  // channel height
static const plint across = 4;            // periodic direction
static const T gravity = 2.5e-5;
static const T viscosity = 0.04;
static const plint steps = 5600;
static const plint every = 400;

// Palabos keeps its walls in cells of their own, so the liquid starts at index 1.
static int initialFlag(plint x, plint, plint z) {
    if (x == 0 || x == length + 1 || z == 0 || z == height + 1) return freeSurfaceFlag::wall;
    return x <= column && z <= column ? freeSurfaceFlag::fluid : freeSurfaceFlag::empty;
}

int main(int argc, char** argv) {
    plbInit(&argc, &argv);
    const T omega = 1. / (3. * viscosity + 0.5);
    SparseBlockStructure3D blocks(createRegularDistribution3D(length + 2, across, height + 2));
    // Surface tension 0 and a negative contact angle switch both models off.
    FreeSurfaceFields3D<T, DESCRIPTOR> fields(blocks, new BGKdynamics<T, DESCRIPTOR>(omega), 1.,
                                              0., -1., Array<T, 3>(0., 0., -gravity));
    fields.periodicityToggle(1, true);
    setToFunction(fields.flag, fields.flag.getBoundingBox(), initialFlag);
    fields.defaultInitialize();

    std::ofstream csv("dam_break_palabos.csv");
    csv << "step,front,height\n";
    for (plint step = 0; step <= steps; ++step) {
        if (step % every == 0) {
            T front = 0, liquid = 0;
            for (plint x = 1; x <= length; ++x) {
                const T fill = fields.volumeFraction.get(x, across / 2, 1);
                if (fill > 0) front = x - 1 + std::min(fill, T(1));
            }
            for (plint z = 1; z <= height; ++z)
                liquid += std::clamp(fields.volumeFraction.get(1 + column / 2, across / 2, z), T(0), T(1));
            csv << step << "," << front / column << "," << liquid / column << std::endl;
        }
        fields.lattice.executeInternalProcessors();
        fields.lattice.evaluateStatistics();
        fields.lattice.incrementTime();
    }
}
