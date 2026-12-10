#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>

namespace memguard::meta {

inline constexpr std::size_t kMaximumRecords = 16'384;
inline constexpr std::size_t kMetadataShardCount = 16;
inline constexpr std::size_t kRecordsPerMetadataShard =
    kMaximumRecords / kMetadataShardCount;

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
    [[nodiscard]] bool insert(const AllocationRecord& record,
                              AllocationRecord* inserted_record) noexcept;
    [[nodiscard]] bool find(void* user_pointer, AllocationRecord* record) const noexcept;
    [[nodiscard]] bool mark_released(void* user_pointer) noexcept;
    [[nodiscard]] bool mark_released(void* user_pointer,
                                     std::uint64_t expected_generation,
                                     std::size_t expected_owner_index) noexcept;
    [[nodiscard]] bool mark_quarantined(void* user_pointer) noexcept;
    [[nodiscard]] bool mark_quarantined(void* user_pointer,
                                        std::uint64_t expected_generation,
                                        std::size_t expected_owner_index) noexcept;
    // Call only after the allocation's OS mapping has been released or its backing slot is safe
    // to reuse. This transition permits the fixed table entry to be overwritten.
    [[nodiscard]] bool mark_reusable(void* user_pointer) noexcept;
    // Fast allocator path: transitions an active allocation directly to reusable
    // after returning its backing block, with identity checks under the shard lock.
    [[nodiscard]] bool mark_reusable_after_fast_release(void* user_pointer,
                                                        std::uint64_t expected_generation,
                                                        std::size_t expected_owner_index) noexcept;
    // Returns false if a shard counter is inconsistent or a summed total overflows.
    // On failure, result is left unchanged.
    [[nodiscard]] bool statistics(MetadataStatistics* result) const noexcept;
    // Invokes a non-allocating visitor while holding the table lock. The visitor must not
    // call back into this store. Returning false stops traversal and returns false.
    [[nodiscard]] bool visit_records(RecordVisitor visitor, void* context) const noexcept;

private:
    struct Shard {
        mutable std::mutex mutex;
        std::array<AllocationRecord, kRecordsPerMetadataShard> records{};
        std::size_t active_allocation_count{0};
        std::size_t active_requested_bytes{0};
        std::size_t reusable_record_count{0};
    };

    [[nodiscard]] static std::size_t shard_index(void* user_pointer) noexcept;
    [[nodiscard]] static std::size_t shard_hash(void* user_pointer) noexcept;
    [[nodiscard]] static std::size_t find_slot(const Shard& shard,
                                               void* user_pointer) noexcept;
    [[nodiscard]] bool mark_released_impl(void* user_pointer,
                                          bool check_identity,
                                          std::uint64_t expected_generation,
                                          std::size_t expected_owner_index) noexcept;

    std::array<Shard, kMetadataShardCount> shards_{};
};

[[nodiscard]] MetadataStore& global_metadata_store() noexcept;

} // namespace memguard::meta
