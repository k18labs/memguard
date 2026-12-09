#pragma once

#include "request_cache.hpp"

namespace memguard::benchmark {

// Builds a bounded route/configuration index and then executes deterministic
// lookup/update requests against it. The allocator adapter must be initialized.
[[nodiscard]] bool run_route_index(const AllocatorAdapter& adapter, std::uint64_t iterations,
                                   std::uint64_t seed, std::span<std::uint64_t> latency_samples,
                                   RequestCacheResult* result) noexcept;

} // namespace memguard::benchmark
