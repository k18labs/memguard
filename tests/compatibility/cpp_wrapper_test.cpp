#include "memguard/memguard.hpp"

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <new>
#include <vector>

struct alignas(64) OverAlignedValue {
    int value;
};

int main() {
    memguard::Config config;
    if (!config || config.set_profile(MG_PROFILE_BALANCED) != MG_STATUS_OK) return 1;
    memguard::Runtime runtime(config);

    {
        auto allocation = memguard::allocate_bytes(37);
        if (!allocation || allocation.size() != 37) return 2;
        auto* bytes = static_cast<unsigned char*>(allocation.get());
        bytes[0] = 0x5a;
        memguard::UniqueAllocation moved(std::move(allocation));
        if (allocation || static_cast<unsigned char*>(moved.get())[0] != 0x5a) return 3;

        std::vector<int, memguard::Allocator<int>> values;
        values.push_back(17);
        values.push_back(23);
        if (values[0] != 17 || values[1] != 23) return 4;

        memguard::Allocator<int> integer_allocator;
        int* const zero_count = integer_allocator.allocate(0);
        if (zero_count == nullptr ||
            reinterpret_cast<std::uintptr_t>(zero_count) % alignof(int) != 0) return 10;
        integer_allocator.deallocate(zero_count, 0);

        std::vector<OverAlignedValue, memguard::Allocator<OverAlignedValue>> aligned_values;
        aligned_values.push_back({31});
        if (aligned_values[0].value != 31 ||
            reinterpret_cast<std::uintptr_t>(aligned_values.data()) % alignof(OverAlignedValue) != 0)
            return 6;

        auto zeroed = memguard::allocate_zeroed_bytes(16);
        for (std::size_t index = 0; index < zeroed.size(); ++index) {
            if (static_cast<unsigned char*>(zeroed.get())[index] != 0) return 7;
        }
    }

    auto outstanding = memguard::allocate_bytes(24);
    if (!outstanding) return 8;
    static_cast<unsigned char*>(outstanding.get())[0] = 0xa7;
    if (runtime.close() != MG_STATUS_BUSY ||
        static_cast<unsigned char*>(outstanding.get())[0] != 0xa7) return 9;
    outstanding.reset();
    if (runtime.close() != MG_STATUS_OK) return 5;
    std::cout << "C++ wrapper tests passed\n";
    return 0;
}
