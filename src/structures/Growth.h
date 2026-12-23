#pragma once
#include <cstddef>
#include <cstdint>
#include <stdexcept>

namespace logistics::structures::detail {
// Check the multiplication before allocating or moving any existing elements.
inline std::size_t next_capacity(std::size_t current, std::size_t element_size) {
    if (current > SIZE_MAX / element_size / 2) {
        throw std::length_error("structure capacity overflow");
    }
    return current == 0 ? 4 : current * 2;
}
}  // namespace logistics::structures::detail
