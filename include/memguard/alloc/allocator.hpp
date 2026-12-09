#pragma once

#include "memguard/policy/config.hpp"
#include "memguard/trace/event_buffer.hpp"

#include <cstddef>
#include <cstdint>

namespace memguard::alloc {

enum class Error : std::uint8_t {
    none,
    invalid_argument,
    not_initialized,
    already_initialized,
    out_of_memory,
    limit_exceeded,
    invalid_pointer,
    double_free,
    redzone_corruption,
    metadata_corruption,
    resource_failure,
    busy,
};

struct Statistics {
    std::size_t live_allocations{0};
    std::size_t live_bytes{0};
    std::size_t peak_live_bytes{0};
    std::size_t failed_allocations{0};
    std::size_t quarantined_bytes{0};
    std::size_t guarded_allocations{0};
    std::size_t dropped_events{0};
    std::size_t small_slab_count{0};
    std::size_t medium_span_leases{0};
    // Free space in medium span arenas only; excludes slabs and dedicated mappings.
    std::size_t span_free_bytes{0};
    std::size_t span_largest_free_range_bytes{0};
    // Total span free bytes outside the single largest contiguous free range.
    std::size_t span_fragmented_free_bytes{0};
    // Total allocator-owned virtual address space, including pool arenas and dedicated mappings.
    std::size_t reserved_virtual_bytes{0};
    // Reserved bytes excluding live requested payload and quarantined backing; includes slack,
    // redzones, guards, and other allocator overhead, so it is not pure fragmentation.
    std::size_t reserved_overhead_and_free_estimate_bytes{0};
};

[[nodiscard]] bool initialize(const policy::RuntimeConfig& config,
                              Error* error = nullptr) noexcept;
[[nodiscard]] bool shutdown(Error* error = nullptr) noexcept;

[[nodiscard]] void* allocate(std::size_t size,
                             std::size_t alignment,
                             bool zero_initialize = false,
                             Error* error = nullptr) noexcept;
[[nodiscard]] bool deallocate(void* pointer, Error* error = nullptr) noexcept;
[[nodiscard]] void* reallocate(void* pointer,
                               std::size_t new_size,
                               Error* error = nullptr) noexcept;

[[nodiscard]] bool validate_heap(Error* error = nullptr) noexcept;
[[nodiscard]] bool get_statistics(Statistics* result,
                                  Error* error = nullptr) noexcept;
[[nodiscard]] bool try_read_event(trace::Event* event) noexcept;
void record_lost_events(std::size_t count) noexcept;

} // namespace memguard::alloc
