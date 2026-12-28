/// Uniform simulation C ABI (cf_sim_*): every scenario is created, stepped and read
/// through the shared surface alone; results are checked against analytic solutions
/// and the solver-specific ABI; and failures are reported instead of thrown.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "cyberfluids/capi.h"
#include "testing.hpp"

namespace {

int fieldIndex(const cf_sim* sim, const char* name) {
    for (int i = 0; i < cf_sim_field_count(sim); ++i)
        if (std::strcmp(cf_sim_field_name(sim, i), name) == 0) return i;
    return -1;
}

double diagnostic(cf_sim* sim, const char* name) {
    for (int i = 0; i < cf_sim_diagnostic_count(sim); ++i)
        if (std::strcmp(cf_sim_diagnostic_name(sim, i), name) == 0) return cf_sim_diagnostic(sim, i);
    return std::nan("");
}

std::vector<double> slice(cf_sim* sim, const char* field, int axis, std::int64_t index) {
    std::int64_t n[3];
    cf_sim_dims(sim, n);
    std::vector<double> out(static_cast<std::size_t>(n[0] * n[1] * n[2] / n[axis]));
    CF_CHECK(cf_sim_read_slice(sim, fieldIndex(sim, field), axis, index, out.data()) == 0);
    return out;
}

double maxDifference(const std::vector<double>& a, const std::vector<double>& b) {
    double m = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) m = std::max(m, std::fabs(a[i] - b[i]));
    return m;
}

cf_sim* sphereTunnel(int backend) {
    return cf_sim_create_wind_tunnel(24, 14, 12, 1.5, 0.05, 8, 7, 6, 2.5, backend);
}

/// The surface every scenario shares: finite, named, readable on every axis.
void checkCommonSurface(cf_sim* sim, const char* label) {
    CF_CHECK(sim != nullptr);
    if (!sim) {
        std::printf("  %s: %s\n", label, cf_last_error());
        return;
    }
    CF_CHECK(cf_sim_run(sim, 5) == 0);
    CF_CHECK(cf_sim_run(sim, 2) == 0);
    CF_CHECK(cf_sim_steps(sim) == 7);
    CF_CHECK(cf_sim_field_count(sim) > 0);

    std::int64_t n[3];
    cf_sim_dims(sim, n);
    for (int f = 0; f < cf_sim_field_count(sim); ++f)
        for (int axis = 0; axis < 3; ++axis)
            for (double v : slice(sim, cf_sim_field_name(sim, f), axis, n[axis] / 2))
                CF_CHECK(std::isfinite(v));
    for (int d = 0; d < cf_sim_diagnostic_count(sim); ++d)
        CF_CHECK(std::isfinite(cf_sim_diagnostic(sim, d)));

    std::vector<double> values(static_cast<std::size_t>(cf_sim_profile_length(sim)));
    std::vector<double> reference(values.size(), -7.0);
    CF_CHECK(cf_sim_read_profile(sim, values.data(), reference.data()) == 0);
    for (double v : values) CF_CHECK(std::isfinite(v));
    if (!cf_sim_profile_has_reference(sim))  // untouched when there is no reference
        for (double r : reference) CF_CHECK(r == -7.0);
    cf_sim_destroy(sim);
}

void testEveryScenario() {
    for (int c = CF_COLLISION_BGK; c <= CF_COLLISION_REGULARIZED; ++c)
        checkCommonSurface(cf_sim_create_cavity2d(12, 10, 1.4, 0.05, c), "cavity2d");
    checkCommonSurface(cf_sim_create_cavity3d(8, 7, 6, 1.4, 0.05), "cavity3d");
    checkCommonSurface(cf_sim_create_poiseuille2d(6, 11, 1.2, 1e-5), "poiseuille");
    checkCommonSurface(cf_sim_create_rayleigh_benard(20, 10, 5000, 1, 0.1, 1e-3), "rayleigh");
    checkCommonSurface(cf_sim_create_shan_chen(16, 12, 1.0, -5, 1, 0.01), "shan_chen");
    checkCommonSurface(cf_sim_create_shan_chen_droplet(24, 20, 1.0, -5, 1.87, 0.12, 6), "droplet");
    checkCommonSurface(cf_sim_create_shan_chen_mixture(16, 12, 1.0, 1.8, 0.7, 0.035), "mixture");
    checkCommonSurface(cf_sim_create_porous(10, 8, 1.0, 1e-5, 0.1), "porous");
    checkCommonSurface(sphereTunnel(CF_BACKEND_CPU), "wind tunnel");
}

/// Slices must agree with the solver-specific ABI cell by cell, on unequal extents
/// so that any axis mix-up shows.
void testSliceLayout() {
    const std::int64_t nx = 24, ny = 14, nz = 12;
    cf_sim* sim = sphereTunnel(CF_BACKEND_CPU);
    cf_wind_tunnel* ref = cf_wind_tunnel_create(nx, ny, nz, 1.5, 0.05);
    cf_wind_tunnel_set_sphere(ref, 8, 7, 6, 2.5);
    cf_sim_run(sim, 20);
    cf_wind_tunnel_run(ref, 20);
    std::vector<double> u(static_cast<std::size_t>(nx * ny * nz * 3));
    cf_wind_tunnel_velocity(ref, u.data());
    const auto at = [&](std::int64_t x, std::int64_t y, std::int64_t z, int c) {
        return u[static_cast<std::size_t>(((x * ny + y) * nz + z) * 3 + c)];
    };
    const auto sx = slice(sim, "uy", 0, 9), sy = slice(sim, "uy", 1, 4), sz = slice(sim, "uz", 2, 3);
    bool same = true;
    for (std::int64_t y = 0; y < ny; ++y)
        for (std::int64_t z = 0; z < nz; ++z)
            same &= sx[static_cast<std::size_t>(y * nz + z)] == at(9, y, z, 1);
    for (std::int64_t x = 0; x < nx; ++x)
        for (std::int64_t z = 0; z < nz; ++z)
            same &= sy[static_cast<std::size_t>(x * nz + z)] == at(x, 4, z, 1);
    for (std::int64_t x = 0; x < nx; ++x)
        for (std::int64_t y = 0; y < ny; ++y)
            same &= sz[static_cast<std::size_t>(x * ny + y)] == at(x, y, 3, 2);
    CF_CHECK(same);
    cf_sim_destroy(sim);
    cf_wind_tunnel_destroy(ref);
}

void testAnalyticReferences() {
    // Poiseuille: converged profile matches the analytic parabola.
    cf_sim* channel = cf_sim_create_poiseuille2d(4, 21, 1.0, 1e-5);
    cf_sim_run(channel, 8000);
    std::vector<double> u(21), exact(21);
    CF_CHECK(cf_sim_profile_has_reference(channel) == 1);
    CF_CHECK(cf_sim_read_profile(channel, u.data(), exact.data()) == 0);
    CF_CHECK(maxDifference(u, exact) < 0.01 * *std::max_element(exact.begin(), exact.end()));
    // At rest-to-steady state the driven flow must keep its initial mass.
    CF_CHECK_CLOSE(diagnostic(channel, "total mass"), 4.0 * 21.0, 1e-8);
    cf_sim_destroy(channel);

    // Porous box: Darcy flux.
    cf_sim* box = cf_sim_create_porous(8, 8, 1.0, 1e-5, 0.1);
    cf_sim_run(box, 1000);
    const double darcy = diagnostic(box, "Darcy flux (analytic)");
    CF_CHECK_CLOSE(diagnostic(box, "mean flux"), darcy, 1e-6 * darcy);
    cf_sim_destroy(box);

    // Nusselt number: 1 in the purely conductive (unperturbed) state.
    cf_sim* rb = cf_sim_create_rayleigh_benard(20, 10, 700, 1, 0.1, 0.0);
    CF_CHECK_CLOSE(diagnostic(rb, "Nusselt number"), 1.0, 1e-12);
    cf_sim_destroy(rb);
}

void testCheckpoint() {
    const char* path = "sim_capi_checkpoint.npy";
    cf_sim* a = cf_sim_create_shan_chen(20, 16, 1.0, -5, 1, 0.01);
    CF_CHECK(cf_sim_checkpoint_supported(a) == 1);
    cf_sim_run(a, 30);
    CF_CHECK(cf_sim_save_checkpoint(a, path) == 0);
    cf_sim_run(a, 30);

    cf_sim* b = cf_sim_create_shan_chen(20, 16, 1.0, -5, 1, 0.01);
    CF_CHECK(cf_sim_load_checkpoint(b, path) == 0);
    cf_sim_run(b, 30);
    CF_CHECK(maxDifference(slice(a, "density", 2, 0), slice(b, "density", 2, 0)) == 0.0);

    cf_sim* other = cf_sim_create_shan_chen(16, 20, 1.0, -5, 1, 0.01);  // same cells, other shape
    CF_CHECK(cf_sim_load_checkpoint(other, path) == -1);
    CF_CHECK(std::strlen(cf_last_error()) > 0);

    cf_sim* mixture = cf_sim_create_shan_chen_mixture(8, 8, 1.0, 1.8, 0.7, 0.03);
    CF_CHECK(cf_sim_checkpoint_supported(mixture) == 0);
    CF_CHECK(cf_sim_save_checkpoint(mixture, path) == -1);
    for (cf_sim* s : {a, b, other, mixture}) cf_sim_destroy(s);
    std::remove(path);
}

void testVtk() {
    const char* path = "sim_capi_export.vtk";
    cf_sim* sim = cf_sim_create_cavity2d(6, 5, 1.4, 0.05, CF_COLLISION_BGK);
    CF_CHECK(cf_sim_write_vtk(sim, path) == 0);
    std::ifstream in(path);
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    CF_CHECK(text.find("DIMENSIONS 6 5 1") != std::string::npos);
    CF_CHECK(text.find("SCALARS density") != std::string::npos);
    CF_CHECK(text.find("VECTORS velocity") != std::string::npos);  // needed for streamlines
    CF_CHECK(cf_sim_write_vtk(sim, "no/such/directory/out.vtk") == -1);
    cf_sim_destroy(sim);
    std::remove(path);
}

void expectRejected(cf_sim* sim, const char* fragment) {
    CF_CHECK(sim == nullptr);
    CF_CHECK(std::strstr(cf_last_error(), fragment) != nullptr);
    cf_sim_destroy(sim);
}

void testErrors() {
    const double nan = std::nan("");
    expectRejected(cf_sim_create_cavity2d(0, 8, 1.0, 0.05, CF_COLLISION_BGK), "extent");
    expectRejected(cf_sim_create_cavity2d(8, 8, 2.0, 0.05, CF_COLLISION_BGK), "omega");
    expectRejected(cf_sim_create_cavity2d(8, 8, nan, 0.05, CF_COLLISION_BGK), "omega");
    expectRejected(cf_sim_create_cavity2d(8, 8, 1.0, nan, CF_COLLISION_BGK), "finite");
    expectRejected(cf_sim_create_cavity2d(8, 8, 1.0, 0.05, 99), "collision");
    expectRejected(cf_sim_create_porous(8, 8, 1.0, 1e-5, 0.0), "solid fraction");
    expectRejected(cf_sim_create_rayleigh_benard(8, 8, -1, 1, 0.1, 0), "positive");
    expectRejected(cf_sim_create_wind_tunnel(2, 8, 8, 1.0, 0.05, 1, 4, 4, 1, CF_BACKEND_CPU),
                   "at least 3");
    expectRejected(sphereTunnel(99), "not available");

    cf_sim* sim = cf_sim_create_cavity2d(4, 4, 1.0, 0.05, CF_COLLISION_BGK);
    double out[16];
    CF_CHECK(cf_sim_run(sim, -1) == -1);
    CF_CHECK(cf_sim_read_slice(sim, 99, 2, 0, out) == -1);
    CF_CHECK(cf_sim_read_slice(sim, 0, 3, 0, out) == -1);
    CF_CHECK(cf_sim_read_slice(sim, 0, 2, 1, out) == -1);
    CF_CHECK(cf_sim_field_name(sim, 99) == nullptr);
    CF_CHECK(cf_sim_diagnostic_name(sim, -1) == nullptr);
    CF_CHECK(std::isnan(cf_sim_diagnostic(sim, 99)));
    cf_sim_destroy(sim);
    cf_sim_destroy(nullptr);
}

/// GPU tunnels run the same physics in fp32; unavailable backends must refuse.
void testGpuBackends() {
    for (int backend : {CF_BACKEND_CUDA, CF_BACKEND_OPENCL}) {
        cf_sim* gpu = sphereTunnel(backend);
        CF_CHECK((gpu != nullptr) == (cf_backend_available(backend) == 1));
        if (!gpu) continue;
        cf_sim* cpu = sphereTunnel(CF_BACKEND_CPU);
        cf_sim_run(cpu, 100);
        cf_sim_run(gpu, 100);
        const double diff = maxDifference(slice(cpu, "ux", 2, 6), slice(gpu, "ux", 2, 6));
        std::printf("sim_capi: backend %d vs CPU Linf/Uin = %.2e\n", backend, diff / 0.05);
        CF_CHECK(diff / 0.05 < 1e-4);
        CF_CHECK(cf_sim_checkpoint_supported(gpu) == 0);
        cf_sim_destroy(cpu);
        cf_sim_destroy(gpu);
    }
}

/// STL import works end to end through the shared library in a geometry build.
void testGeometry() {
    cf_sim* sim = cf_sim_create_wind_tunnel_stl(CF_CUBE_STL, 6, 4, 6, 4, 1.5, 0.05, CF_BACKEND_CPU);
    CF_CHECK((sim != nullptr) == (cf_geometry_available() == 1));
    if (!sim) {
        CF_CHECK(std::strstr(cf_last_error(), "CYBERFLUIDS_GEOMETRY") != nullptr);
        return;
    }
    std::int64_t n[3];
    cf_sim_dims(sim, n);
    const auto solid = slice(sim, "solid", 0, n[0] / 2 - 1);
    CF_CHECK(*std::max_element(solid.begin(), solid.end()) > 0.9);
    cf_sim_destroy(sim);
    expectRejected(
        cf_sim_create_wind_tunnel_stl("missing.stl", 6, 4, 6, 4, 1.5, 0.05, CF_BACKEND_CPU), "");
}

}  // namespace

int main() {
    testEveryScenario();
    testSliceLayout();
    testAnalyticReferences();
    testCheckpoint();
    testVtk();
    testErrors();
    testGpuBackends();
    testGeometry();
    if (cftest::failures == 0) std::printf("sim_capi: all checks passed\n");
    return cftest::failures;
}
