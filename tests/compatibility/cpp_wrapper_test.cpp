#include "memguard/memguard.hpp"

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <new>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

struct alignas(64) OverAlignedValue {
    int value;
};

int main() {
    static_assert(std::allocator_traits<memguard::Allocator<int>>::is_always_equal::value);
    static_assert(std::is_nothrow_move_constructible_v<memguard::UniqueAllocation>);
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
        memguard::Allocator<OverAlignedValue> over_aligned_allocator;
        OverAlignedValue* const aligned_zero_count = over_aligned_allocator.allocate(0);
        if (aligned_zero_count == nullptr || reinterpret_cast<std::uintptr_t>(aligned_zero_count) %
                alignof(OverAlignedValue) != 0) return 19;
        over_aligned_allocator.deallocate(aligned_zero_count, 0);

        using AlignedMapValue = std::pair<const int, OverAlignedValue>;
        using AlignedMap = std::map<int, OverAlignedValue, std::less<int>,
                                    memguard::Allocator<AlignedMapValue>>;
        AlignedMap aligned_map;
        aligned_map.emplace(7, OverAlignedValue{41});
        aligned_map.emplace(11, OverAlignedValue{43});
        const auto map_entry = aligned_map.find(7);
        if (map_entry == aligned_map.end() || map_entry->second.value != 41 ||
            reinterpret_cast<std::uintptr_t>(&map_entry->second) % alignof(OverAlignedValue) != 0)
            return 11;
        AlignedMap copied_map(aligned_map);
        if (copied_map.size() != 2 || copied_map.at(11).value != 43) return 12;
        copied_map.erase(7);
        if (copied_map.size() != 1 || copied_map.begin()->first != 11) return 13;

        using RouteValue = std::pair<const std::uint64_t, std::string>;
        using RouteMap = std::unordered_map<std::uint64_t, std::string, std::hash<std::uint64_t>,
                                            std::equal_to<std::uint64_t>, memguard::Allocator<RouteValue>>;
        RouteMap routes;
        routes.reserve(96);
        for (std::uint64_t route = 0; route < 96; ++route) {
            routes.emplace(route, "route-" + std::to_string(route));
        }
        routes.rehash(257);
        RouteMap copied_routes(routes);
        for (std::uint64_t route = 0; route < 96; ++route) {
            const auto found = copied_routes.find(route);
            if (found == copied_routes.end() || found->second != "route-" + std::to_string(route)) return 15;
        }
        for (std::uint64_t route = 0; route < 96; route += 2) copied_routes.erase(route);
        if (copied_routes.size() != 48 || copied_routes.at(95) != "route-95") return 16;

        std::list<OverAlignedValue, memguard::Allocator<OverAlignedValue>> aligned_list;
        aligned_list.push_back({53});
        aligned_list.push_back({59});
        if (aligned_list.size() != 2 || aligned_list.front().value != 53 ||
            reinterpret_cast<std::uintptr_t>(&aligned_list.front()) % alignof(OverAlignedValue) != 0)
            return 17;

        auto shared_value = std::allocate_shared<OverAlignedValue>(
            memguard::Allocator<OverAlignedValue>{}, OverAlignedValue{61});
        if (shared_value->value != 61 ||
            reinterpret_cast<std::uintptr_t>(shared_value.get()) % alignof(OverAlignedValue) != 0)
            return 18;

        memguard::Allocator<int> bounded_allocator;
        bool rejected_oversized_count = false;
        try {
            static_cast<void>(bounded_allocator.allocate(bounded_allocator.max_size() + 1));
        } catch (const std::bad_array_new_length&) {
            rejected_oversized_count = true;
        }
        if (!rejected_oversized_count) return 14;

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
