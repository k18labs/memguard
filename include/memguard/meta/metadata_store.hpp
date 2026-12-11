#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <mutex>

namespace memguard::meta {

inline constexpr std::size_t kMaximumRecords = 16'384;
inline constexpr std::size_t kMetadataShardCount = 16;
// Retained as a sizing reference for tests and reporting only. The global node
// pool is shared across all pointer shards; this is not a per-shard limit.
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

struct InsertFailureDiagnostics {
    std::size_t active_allocation_count{0};
    std::size_t reusable_record_count{0};
    std::size_t free_node_count{0};
    unsigned failure_reason{0};
};

// A fixed-size ownership index. It never allocates through the process allocator.
// Active records are never evicted. Reusable stale-pointer history is retained
// until the global pool needs a node, then the oldest reusable entry is recycled.
class MetadataStore final {
public:
    using RecordVisitor = bool (*)(const AllocationRecord&, void*) noexcept;

    MetadataStore();
    MetadataStore(const MetadataStore&) = delete;
    MetadataStore& operator=(const MetadataStore&) = delete;

    [[nodiscard]] bool insert(const AllocationRecord& record) noexcept;
    [[nodiscard]] bool insert(const AllocationRecord& record,
                              AllocationRecord* inserted_record) noexcept;
    [[nodiscard]] InsertFailureDiagnostics last_insert_failure_diagnostics() const noexcept;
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
        std::array<std::uint16_t, kMaximumRecords> buckets{};
        std::size_t active_allocation_count{0};
        std::size_t active_requested_bytes{0};
        std::size_t reusable_record_count{0};
        Shard() noexcept { buckets.fill(std::numeric_limits<std::uint16_t>::max()); }
    };

    struct Node {
        AllocationRecord record{};
        std::uint16_t next_free{std::numeric_limits<std::uint16_t>::max()};
        std::uint16_t bucket_previous{std::numeric_limits<std::uint16_t>::max()};
        std::uint16_t bucket_next{std::numeric_limits<std::uint16_t>::max()};
        bool in_use{false};
        std::uint16_t next_reusable{std::numeric_limits<std::uint16_t>::max()};
        std::uint16_t previous_reusable{std::numeric_limits<std::uint16_t>::max()};
        std::uint16_t next_reusable_same_shard{std::numeric_limits<std::uint16_t>::max()};
        std::uint16_t previous_reusable_same_shard{std::numeric_limits<std::uint16_t>::max()};
    };

    [[nodiscard]] static std::size_t shard_index(void* user_pointer) noexcept;
    [[nodiscard]] static std::size_t shard_hash(void* user_pointer) noexcept;
    [[nodiscard]] std::uint16_t find_node(const Shard& shard, void* user_pointer) const noexcept;
    [[nodiscard]] bool link_node(Shard& shard, std::uint16_t node_id) noexcept;
    void unlink_node(Shard& shard, std::uint16_t node_id) noexcept;
    [[nodiscard]] std::uint16_t take_free_node() noexcept;
    void return_free_node(std::uint16_t node_id) noexcept;
    void push_reusable_node(std::uint16_t node_id) noexcept;
    void remove_reusable_node(std::uint16_t node_id) noexcept;
    [[nodiscard]] bool mark_released_impl(void* user_pointer,
                                          bool check_identity,
                                          std::uint64_t expected_generation,
                                          std::size_t expected_owner_index) noexcept;

    std::array<Shard, kMetadataShardCount> shards_{};
    std::array<Node, kMaximumRecords> nodes_{};
    std::uint16_t free_head_{std::numeric_limits<std::uint16_t>::max()};
    std::uint16_t reusable_head_{std::numeric_limits<std::uint16_t>::max()};
    std::uint16_t reusable_tail_{std::numeric_limits<std::uint16_t>::max()};
    std::array<std::uint16_t, kMetadataShardCount> reusable_shard_head_{};
    std::array<std::uint16_t, kMetadataShardCount> reusable_shard_tail_{};
    mutable std::mutex pool_mutex_;
    unsigned last_insert_failure_reason_{0};
};

[[nodiscard]] MetadataStore& global_metadata_store() noexcept;

} // namespace memguard::meta
