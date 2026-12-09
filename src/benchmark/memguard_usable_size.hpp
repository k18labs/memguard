#pragma once

#include <cstddef>

// Internal bridge for the benchmark harness. This is not part of Memguard's public API.
namespace memguard::alloc::benchmark_internal {

// Return contiguous writable user-payload capacity before Memguard's trailing redzone.
// Guard pages and allocator metadata are excluded. Call only while the allocator is live.
[[nodiscard]] bool usable_payload_capacity(void* pointer, std::size_t* capacity) noexcept;

} // namespace memguard::alloc::benchmark_internal
