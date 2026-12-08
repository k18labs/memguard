#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>

namespace memguard::meta {

inline constexpr std::size_t kMaximumRecords = 16'384;

enum class LifecycleState : std::uint8_t {
    empty,
    allocated,
    released,
    quarantined,
    reusable,
};

struct AllocationRecord {
    void* user_pointer;
    void* mapping_base;
    std::size_t mapping_size;
    std::size_t requested_size;
    std::size_t alignment;
    std::size_t owner_index;
    std::uint64_t generation;
    LifecycleState lifecycle;
};

struct MetadataStatistics {
    std::size_t active_allocation_count;
    std::size_t active_requested_bytes;
    std::size_t reusable_record_count;
    std::size_t capacity;
};

// A fixed-size ownership index. It never allocates through the process allocator.
class MetadataStore final {
public:
    using RecordVisitor = bool (*)(const AllocationRecord&, void*) noexcept;

    MetadataStore() = default;
    MetadataStore(const MetadataStore&) = delete;
    MetadataStore& operator=(const MetadataStore&) = delete;

    [[nodiscard]] bool insert(const AllocationRecord& record) noexcept;
    [[nodiscard]] bool find(void* user_pointer, AllocationRecord* record) const noexcept;
    [[nodiscard]] bool mark_released(void* user_pointer) noexcept;
    [[nodiscard]] bool mark_quarantined(void* user_pointer) noexcept;
    // Call only after the allocation's OS mapping has been released or its backing slot is safe
    // to reuse. This transition permits the fixed table entry to be overwritten.
    [[nodiscard]] bool mark_reusable(void* user_pointer) noexcept;
    [[nodiscard]] bool statistics(MetadataStatistics* result) const noexcept;
    // Invokes a non-allocating visitor while holding the table lock. The visitor must not
    // call back into this store. Returning false stops traversal and returns false.
    [[nodiscard]] bool visit_records(RecordVisitor visitor, void* context) const noexcept;

private:
    [[nodiscard]] std::size_t find_slot(void* user_pointer) const noexcept;

    mutable std::mutex mutex_;
    std::array<AllocationRecord, kMaximumRecords> records_{};
    std::size_t active_allocation_count_{0};
    std::size_t active_requested_bytes_{0};
    std::size_t reusable_record_count_{0};
};

[[nodiscard]] MetadataStore& global_metadata_store() noexcept;

} // namespace memguard::meta
