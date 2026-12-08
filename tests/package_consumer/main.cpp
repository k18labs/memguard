#include <memguard/core/checked_math.hpp>

#include <cstddef>

int main() {
    std::size_t result = 0;
    return memguard::core::checked_add(20, 22, &result) && result == 42 ? 0 : 1;
}
