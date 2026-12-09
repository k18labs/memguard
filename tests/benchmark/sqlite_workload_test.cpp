#include "allocator_backend.hpp"
#include "sqlite_workload.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <string_view>

namespace {

bool check(const bool condition, const std::string_view message) {
    if (!condition) std::cerr << "FAIL: " << message << '\n';
    return condition;
}

bool same_logic(const memguard::benchmark::SqliteWorkloadResult& left,
                const memguard::benchmark::SqliteWorkloadResult& right) {
    return left.request_count == right.request_count && left.update_count == right.update_count &&
        left.checksum == right.checksum;
}

} // namespace

int main() {
    using namespace memguard::benchmark;
    constexpr std::uint64_t iterations = 128;
    constexpr std::uint64_t seed = 0x4d656d4775617264ULL;
    std::array<std::uint64_t, 32> samples{};
    bool ok = true;
    SqliteWorkloadResult system_result{};
    const auto* const system = find_allocator_adapter("system_malloc");
    ok &= check(system != nullptr && system->initialize(), "system allocator initializes");
    if (system != nullptr) {
        ok &= check(run_sqlite_workload(*system, iterations, seed, samples, &system_result),
                    "SQLite workload runs through system allocator");
        ok &= check(shutdown_sqlite_workload(), "SQLite shuts down before system allocator");
        ok &= check(system->shutdown(nullptr), "system allocator shuts down");
    }
    ok &= check(system_result.request_count == iterations, "SQLite reports the exact request count");
    ok &= check(system_result.update_count == 26, "SQLite reports the exact prepared update count");
    ok &= check(system_result.sample_count == samples.size(), "SQLite records the requested latency samples");
    ok &= check(system_result.allocation_count > 0, "SQLite allocations are routed through the adapter");

    SqliteWorkloadResult memguard_result{};
    const auto* const memguard = find_allocator_adapter("memguard");
    ok &= check(memguard != nullptr && memguard->initialize(), "memguard allocator initializes");
    if (memguard != nullptr) {
        ok &= check(run_sqlite_workload(*memguard, iterations, seed, samples, &memguard_result),
                    "SQLite workload runs through memguard");
        ok &= check(shutdown_sqlite_workload(), "SQLite shuts down before memguard");
        AllocatorMemoryStats stats{};
        ok &= check(memguard->shutdown(&stats), "memguard shuts down after SQLite releases all objects");
        ok &= check(stats.live_allocations == 0 && stats.live_bytes == 0,
                    "SQLite global allocations are released before memguard shutdown");
    }
    ok &= check(same_logic(system_result, memguard_result),
                "SQLite request counts, updates, and checksum match between allocators");
    ok &= check(memguard_result.allocation_count > 0, "SQLite allocations use memguard");
    ok &= check(memguard_result.sample_count == samples.size(), "memguard SQLite samples are complete");

    SqliteWorkloadResult repeat_result{};
    if (system != nullptr && system->initialize()) {
        ok &= check(run_sqlite_workload(*system, iterations, seed, samples, &repeat_result),
                    "SQLite workload can be reconfigured after shutdown");
        ok &= check(shutdown_sqlite_workload(), "repeated SQLite instance shuts down");
        ok &= check(system->shutdown(nullptr), "system allocator shuts down after repeat");
    }
    ok &= check(same_logic(system_result, repeat_result), "SQLite workload checksum repeats deterministically");
    return ok ? 0 : 1;
}
