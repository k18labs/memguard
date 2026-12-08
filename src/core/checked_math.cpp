#include "memguard/core/checked_math.hpp"

#include <limits>

namespace memguard::core {

bool checked_add(const std::size_t left,
                 const std::size_t right,
                 std::size_t* const result) noexcept {
    if (result == nullptr || right > std::numeric_limits<std::size_t>::max() - left) {
        return false;
    }
    *result = left + right;
    return true;
}

bool checked_multiply(const std::size_t left,
                      const std::size_t right,
                      std::size_t* const result) noexcept {
    if (result == nullptr ||
        (left != 0 && right > std::numeric_limits<std::size_t>::max() / left)) {
        return false;
    }
    *result = left * right;
    return true;
}

} // namespace memguard::core
