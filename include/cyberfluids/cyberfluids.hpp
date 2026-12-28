#pragma once

/// Cyberfluids — zero-legacy C++20 Lattice Boltzmann CFD engine.
/// Umbrella header: a single include for the public API.
///
/// The NumPP-backed headers (populations, fields, lattice) require NumPP on the
/// include path; link `numpp::numpp`. The descriptor/Concept layer is
/// dependency-free.

#include "cyberfluids/core/descriptor.hpp"
#include "cyberfluids/core/descriptors.hpp"
#include "cyberfluids/core/geometry.hpp"
#include "cyberfluids/core/cell.hpp"
#include "cyberfluids/core/dynamics.hpp"
#include "cyberfluids/core/populations.hpp"
#include "cyberfluids/core/fields.hpp"
#include "cyberfluids/core/flags.hpp"
#include "cyberfluids/core/units.hpp"
#include "cyberfluids/boundary/free_slip.hpp"
#include "cyberfluids/boundary/momentum_exchange.hpp"
#include "cyberfluids/core/external_traits.hpp"
#include "cyberfluids/core/external.hpp"
#include "cyberfluids/core/lattice.hpp"
#include "cyberfluids/dynamics/bgk.hpp"
#include "cyberfluids/dynamics/trt.hpp"
#include "cyberfluids/dynamics/mrt.hpp"
#include "cyberfluids/dynamics/regularized.hpp"
#include "cyberfluids/dynamics/forced.hpp"
#include "cyberfluids/dynamics/smagorinsky.hpp"
#include "cyberfluids/dynamics/advection_diffusion.hpp"
#include "cyberfluids/timestep/coupling.hpp"
#include "cyberfluids/timestep/buoyancy.hpp"
#include "cyberfluids/timestep/shan_chen.hpp"
#include "cyberfluids/physics/shan_chen_eos.hpp"
#include "cyberfluids/io/vtk_writer.hpp"
