#pragma once

#include "allocator_backend.hpp"

#include <cstdint>
#include <cstddef>
#include <span>

namespace memguard::benchmark {

inline constexpr std::size_t kRouteIndexEntries = 512;

struct RequestCacheResult {
    std::uint64_t request_count{0};
    std::uint64_t allocation_count{0};
    std::uint64_t eviction_count{0};
    std::uint64_t update_count{0};
    std::uint64_t checksum{0};
    std::uint64_t outstanding_allocations{0};
    std::uint64_t sample_count{0};
};

// Runs one thread-local cache trace. The adapter must already be initialized.
[[nodiscard]] bool run_request_cache(const AllocatorAdapter& adapter, std::uint64_t iterations,
                                    std::uint64_t seed, std::span<std::uint64_t> latency_samples,
                                    RequestCacheResult* result) noexcept;

} // namespace memguard::benchmark
