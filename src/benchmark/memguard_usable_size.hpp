#pragma once

#include <cstddef>

// Internal bridge for the benchmark harness. This is not part of Memguard's public API.
namespace memguard::alloc::benchmark_internal {

enum class AllocationFailureSite : unsigned char {
    none,
    owner_slots,
    virtual_reserve,
    metadata_insert,
};

struct MetadataFailureDiagnostics {
    std::size_t active_allocation_count{0};
    std::size_t reusable_record_count{0};
    std::size_t free_node_count{0};
    unsigned failure_reason{0};
};

// Return contiguous writable user-payload capacity before Memguard's trailing redzone.
// Guard pages and allocator metadata are excluded. Call only while the allocator is live.
[[nodiscard]] bool usable_payload_capacity(void* pointer, std::size_t* capacity) noexcept;
[[nodiscard]] AllocationFailureSite last_allocation_failure_site() noexcept;
[[nodiscard]] MetadataFailureDiagnostics last_metadata_failure_diagnostics() noexcept;

} // namespace memguard::alloc::benchmark_internal
