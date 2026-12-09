#include "allocator_backend.hpp"
#include "request_cache.hpp"
#include "route_index.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <string_view>

namespace {

bool check(const bool condition, const std::string_view message) {
    if (!condition) std::cerr << "FAIL: " << message << '\n';
    return condition;
}

bool same_logical_result(const memguard::benchmark::RequestCacheResult& left,
                         const memguard::benchmark::RequestCacheResult& right) {
    return left.request_count == right.request_count &&
        left.allocation_count == right.allocation_count &&
        left.eviction_count == right.eviction_count && left.update_count == right.update_count &&
        left.checksum == right.checksum;
}

} // namespace

int main() {
    using namespace memguard::benchmark;
    constexpr std::uint64_t iterations = 128;
    constexpr std::uint64_t seed = 0x4d656d4775617264ULL;
    constexpr std::uint64_t expected_checksum = 14776222879866705653ULL;
    bool ok = true;
    RequestCacheResult system_result{};
    const auto* const system = find_allocator_adapter("system_malloc");
    ok &= check(system != nullptr && system->initialize(), "system allocator initializes");
    if (system != nullptr) {
        ok &= check(run_request_cache(*system, iterations, seed, {}, &system_result),
                    "system request-cache workload succeeds");
        ok &= check(system->shutdown(nullptr), "system allocator shuts down");
    }
    ok &= check(system_result.request_count == iterations, "fixed trace reports exact request count");
    ok &= check(system_result.eviction_count == 12, "fixed trace reports exact FIFO eviction count");
    ok &= check(system_result.checksum == expected_checksum, "fixed trace has the expected stable checksum");
    ok &= check(system_result.allocation_count > 0, "request cache uses adapter allocations");
    ok &= check(system_result.update_count == 28, "fixed trace reports exact update count");
    ok &= check(system_result.outstanding_allocations == 0, "all PMR objects are released before return");

    RequestCacheResult memguard_result{};
    const auto* const memguard = find_allocator_adapter("memguard");
    ok &= check(memguard != nullptr && memguard->initialize(), "memguard allocator initializes");
    if (memguard != nullptr) {
        ok &= check(run_request_cache(*memguard, iterations, seed, {}, &memguard_result),
                    "memguard request-cache workload succeeds");
        AllocatorMemoryStats stats{};
        ok &= check(memguard->shutdown(&stats), "memguard allocator shuts down");
        ok &= check(stats.live_allocations == 0 && stats.live_bytes == 0,
                    "memguard reports zero live allocations after request-cache teardown");
    }
    ok &= check(same_logical_result(system_result, memguard_result),
                "system and memguard produce identical deterministic request-cache results");
    ok &= check(memguard_result.outstanding_allocations == 0,
                "memguard PMR objects are released before return");

    RequestCacheResult repeated_result{};
    if (system != nullptr && system->initialize()) {
        ok &= check(run_request_cache(*system, iterations, seed, {}, &repeated_result),
                    "repeated trace succeeds");
        ok &= check(system->shutdown(nullptr), "system allocator shuts down after repeated trace");
    }
    ok &= check(same_logical_result(system_result, repeated_result),
                "same seed and operation count repeat identically");

    RequestCacheResult system_index{};
    if (system != nullptr && system->initialize()) {
        ok &= check(run_route_index(*system, iterations, seed, {}, &system_index),
                    "system route/config index workload succeeds");
        ok &= check(system->shutdown(nullptr), "system allocator shuts down after route index");
    }
    ok &= check(system_index.request_count == iterations && system_index.update_count == 26,
                "route index reports exact request and update counts");
    ok &= check(system_index.allocation_count > 0 && system_index.outstanding_allocations == 0,
                "route index allocations are counted and released");
    RequestCacheResult memguard_index{};
    if (memguard != nullptr && memguard->initialize()) {
        ok &= check(run_route_index(*memguard, iterations, seed, {}, &memguard_index),
                    "memguard route/config index workload succeeds");
        AllocatorMemoryStats stats{};
        ok &= check(memguard->shutdown(&stats), "memguard shuts down after route index");
        ok &= check(stats.live_allocations == 0 && stats.live_bytes == 0,
                    "memguard releases route index allocations");
    }
    ok &= check(same_logical_result(system_index, memguard_index),
                "route index logical results match across allocators");
    return ok ? 0 : 1;
}
