#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

#include <numpp/core/creation.hpp>
#include <numpp/core/dtype.hpp>
#include <numpp/core/ndarray.hpp>

namespace cyberfluids {

/// What a cell of a free-surface domain holds.
enum class CellFlag : std::uint8_t {
    Gas,        ///< empty; not simulated
    Interface,  ///< partly filled; separates Fluid from Gas
    Fluid,      ///< full
    Solid,      ///< fixed wall
    Body,       ///< inside a moving body
};

/// True for cells that carry populations.
constexpr bool isWet(CellFlag f) { return f == CellFlag::Fluid || f == CellFlag::Interface; }
/// True for cells that reflect populations.
constexpr bool isObstacle(CellFlag f) { return f == CellFlag::Solid || f == CellFlag::Body; }

/// One CellFlag per cell of a 3D lattice, in the lattice's own cell order
/// (z fastest), stored as bytes in a NumPP array. See
/// openspec/specs/core-data-structures/spec.md.
class FlagField {
public:
    FlagField(std::int64_t nx, std::int64_t ny, std::int64_t nz, CellFlag fill = CellFlag::Gas)
        : n_{nx, ny, nz}, data_(numpp::zeros({nx, ny, nz}, numpp::kUInt8)) {
        std::fill_n(data_.typed_data<std::uint8_t>(), ncells(), static_cast<std::uint8_t>(fill));
    }

    std::int64_t extent(int axis) const { return n_[axis]; }
    std::int64_t ncells() const { return n_[0] * n_[1] * n_[2]; }
    std::int64_t index(std::int64_t x, std::int64_t y, std::int64_t z) const {
        return (x * n_[1] + y) * n_[2] + z;
    }

    CellFlag operator[](std::int64_t c) const {
        return static_cast<CellFlag>(bytes()[c]);
    }
    CellFlag operator()(std::int64_t x, std::int64_t y, std::int64_t z) const {
        return (*this)[index(x, y, z)];
    }
    void set(std::int64_t c, CellFlag f) {
        bytes()[c] = static_cast<std::uint8_t>(f);
    }
    void set(std::int64_t x, std::int64_t y, std::int64_t z, CellFlag f) { set(index(x, y, z), f); }

    std::int64_t count(CellFlag f) const {
        const auto* p = data_.typed_data<std::uint8_t>();
        return std::count(p, p + ncells(), static_cast<std::uint8_t>(f));
    }

    numpp::ndarray& array() { return data_; }
    const numpp::ndarray& array() const { return data_; }

private:
    // Unchecked for speed; see PopulationField.
    std::uint8_t* bytes() { return reinterpret_cast<std::uint8_t*>(data_.bytes()); }
    const std::uint8_t* bytes() const {
        return reinterpret_cast<const std::uint8_t*>(data_.bytes());
    }

    std::array<std::int64_t, 3> n_;
    numpp::ndarray data_;
};

}  // namespace cyberfluids
