/// The ONLY translation unit that includes CyberMeshGenerator. It reads a mesh
/// and voxelizes it, then re-indexes CMG's x-fastest grid into Cyberfluids'
/// z-fastest VoxelField. Keeping CMG confined here means the core library and all
/// public headers stay CMG-free.

#include "cyberfluids/geometry/cmg_loader.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>

#include "cmg/io/io.hpp"
#include "cmg/voxelize/voxelize.hpp"

namespace cyberfluids::geometry {

namespace {

cmg::PLC readMesh(const std::string& path) {
    auto plc = cmg::io::read_plc(path);
    if (!plc) throw GeometryError("read_plc('" + path + "'): " + plc.error().message);
    return *std::move(plc);
}

VoxelField voxelizeMesh(const cmg::PLC& plc, const std::string& path, int resolution, int pad) {
    cmg::voxelize::VoxelOptions opts;
    opts.resolution = resolution;
    opts.pad = pad;
    opts.mode = cmg::voxelize::VoxelMode::SignedDistance;
    auto grid = cmg::voxelize::voxelize(plc, opts);
    if (!grid) throw GeometryError("voxelize('" + path + "'): " + grid.error().message);

    // CMG's grid.distance is x-fastest ((k*ny+j)*nx+i); re-index into our
    // z-fastest VoxelField via the shared, unit-tested helper (never a memcpy).
    return fromXFastest(grid->nx, grid->ny, grid->nz, grid->spacing,
                        {grid->origin.x, grid->origin.y, grid->origin.z}, grid->distance);
}

/// CMG divides the longest side of the points' bounding box into `resolution` cells.
/// Widen that side to a whole number of cells of size `spacing`, using two points that
/// no facet refers to, and return the number of cells.
int fitBoundsToSpacing(cmg::PLC& plc, double spacing) {
    if (plc.points.empty()) return 1;  // CMG reports the error
    std::array<double, 3> lo, hi;
    lo.fill(std::numeric_limits<double>::max());
    hi.fill(std::numeric_limits<double>::lowest());
    for (const auto& p : plc.points) {
        const std::array<double, 3> x{double(p.x), double(p.y), double(p.z)};
        for (int a = 0; a < 3; ++a) {
            lo[a] = std::min(lo[a], x[a]);
            hi[a] = std::max(hi[a], x[a]);
        }
    }
    int longest = 0;
    for (int a = 1; a < 3; ++a)
        if (hi[a] - lo[a] > hi[longest] - lo[longest]) longest = a;

    const double length = hi[longest] - lo[longest];
    // The tolerance keeps rounding in the file from adding a cell to an exact fit.
    const double cells = std::max(1.0, std::ceil(length / spacing - 1e-6));
    if (cells > std::numeric_limits<int>::max())
        throw GeometryError("voxelize: spacing is too small for the mesh");
    const double margin = std::max(0.0, (cells * spacing - length) / 2);
    lo[longest] -= margin;
    hi[longest] += margin;
    for (const auto& corner : {lo, hi}) {
        auto p = plc.points.front();
        p.x = corner[0];
        p.y = corner[1];
        p.z = corner[2];
        plc.points.push_back(p);
    }
    return static_cast<int>(cells);
}

}  // namespace

VoxelField loadAndVoxelize(const std::string& path, int resolution, int pad) {
    return voxelizeMesh(readMesh(path), path, resolution, pad);
}

VoxelField loadAndVoxelize(const std::string& path, VoxelSize size) {
    if (!(size.spacing > 0.0) || !std::isfinite(size.spacing))
        throw GeometryError("voxelize: spacing must be positive and finite");
    auto plc = readMesh(path);
    const int cells = fitBoundsToSpacing(plc, size.spacing);
    VoxelField field = voxelizeMesh(plc, path, cells, size.pad);
    field.spacing = size.spacing;  // drop the rounding of (cells * spacing) / cells
    return field;
}

}  // namespace cyberfluids::geometry
