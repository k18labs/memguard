#pragma once

#include "allocator_backend.hpp"

#include <cstdint>
#include <span>

namespace memguard::benchmark {

struct SqliteWorkloadResult {
    std::uint64_t request_count{0};
    std::uint64_t allocation_count{0};
    std::uint64_t update_count{0};
    std::uint64_t checksum{0};
    std::uint64_t sample_count{0};
};

// Installs the selected benchmark allocator in SQLite before library
// initialization, runs one bounded in-memory SQL workload, and closes SQLite.
// The worker process must run only one SQLite benchmark instance at a time.
[[nodiscard]] bool run_sqlite_workload(const AllocatorAdapter& adapter, std::uint64_t iterations,
                                      std::uint64_t seed, std::span<std::uint64_t> latency_samples,
                                      SqliteWorkloadResult* result) noexcept;

// Explicitly shuts SQLite down so its global allocations are returned before
// the benchmark allocator itself is shut down.
[[nodiscard]] bool shutdown_sqlite_workload() noexcept;

} // namespace memguard::benchmark
