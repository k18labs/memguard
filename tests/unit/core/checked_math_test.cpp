#include "memguard/core/checked_math.hpp"

#include <cstddef>
#include <iostream>
#include <limits>

namespace {

int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

void test_add() {
    std::size_t result = 99;
    expect(memguard::core::checked_add(0, 0, &result) && result == 0,
           "zero plus zero is zero");
    expect(memguard::core::checked_add(1, 2, &result) && result == 3,
           "ordinary addition returns the sum");
    expect(memguard::core::checked_add(std::numeric_limits<std::size_t>::max() - 1,
                                       1, &result) &&
               result == std::numeric_limits<std::size_t>::max(),
           "addition accepts the exact maximum");
    result = 99;
    expect(!memguard::core::checked_add(std::numeric_limits<std::size_t>::max(),
                                        1, &result),
           "addition rejects overflow");
    expect(result == 99, "failed addition leaves output unchanged");
    expect(!memguard::core::checked_add(1, 2, nullptr),
           "addition rejects a null output pointer");
}

void test_multiply() {
    std::size_t result = 99;
    expect(memguard::core::checked_multiply(0, 42, &result) && result == 0,
           "zero times a value is zero");
    expect(memguard::core::checked_multiply(6, 7, &result) && result == 42,
           "ordinary multiplication returns the product");
    expect(memguard::core::checked_multiply(std::numeric_limits<std::size_t>::max(),
                                            1, &result) &&
               result == std::numeric_limits<std::size_t>::max(),
           "multiplication accepts the exact maximum");
    result = 99;
    expect(!memguard::core::checked_multiply(
               std::numeric_limits<std::size_t>::max(), 2, &result),
           "multiplication rejects overflow");
    expect(result == 99, "failed multiplication leaves output unchanged");
    expect(!memguard::core::checked_multiply(6, 7, nullptr),
           "multiplication rejects a null output pointer");
}

} // namespace

int main() {
    test_add();
    test_multiply();
    if (failures != 0) {
        std::cerr << failures << " checked arithmetic assertion(s) failed\n";
        return 1;
    }
    std::cout << "checked arithmetic tests passed\n";
    return 0;
}
