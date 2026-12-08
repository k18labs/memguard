#pragma once

#include <cstddef>

namespace memguard::core {

// Returns false for overflow or a null output pointer. On failure, *result is unchanged.
[[nodiscard]] bool checked_add(std::size_t left,
                               std::size_t right,
                               std::size_t* result) noexcept;

// Returns false for overflow or a null output pointer. On failure, *result is unchanged.
[[nodiscard]] bool checked_multiply(std::size_t left,
                                    std::size_t right,
                                    std::size_t* result) noexcept;

} // namespace memguard::core
