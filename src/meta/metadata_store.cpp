#include "memguard/meta/metadata_store.hpp"

#include "memguard/core/checked_math.hpp"

#include <limits>

namespace memguard::meta {
namespace {

static_assert((kMaximumRecords & (kMaximumRecords - 1)) == 0,
              "metadata capacity must be a power of two");
static_assert((kMetadataShardCount & (kMetadataShardCount - 1)) == 0,
              "metadata shard count must be a power of two");
static_assert(kMaximumRecords % kMetadataShardCount == 0,
              "metadata capacity must divide evenly across shards");
static_assert((kRecordsPerMetadataShard & (kRecordsPerMetadataShard - 1)) == 0,
              "metadata shard capacity must be a power of two");

bool is_power_of_two(const std::size_t value) noexcept {
    return value != 0 && (value & (value - 1)) == 0;
}

std::uint64_t hash_pointer(const void* const pointer) noexcept {
    std::uint64_t value = static_cast<std::uint64_t>(
        reinterpret_cast<std::uintptr_t>(pointer));
    value ^= value >> 33;
    value *= UINT64_C(0xff51afd7ed558ccd);
    value ^= value >> 33;
    value *= UINT64_C(0xc4ceb9fe1a85ec53);
    value ^= value >> 33;
    return value;
}

bool reserve_active_bytes(std::size_t& counter,
                          const std::size_t bytes) noexcept {
    std::size_t next = 0;
    if (!core::checked_add(counter, bytes, &next)) return false;
    counter = next;
    return true;
}

bool release_active_bytes(std::size_t& counter,
                          const std::size_t bytes) noexcept {
    if (bytes > counter) return false;
    counter -= bytes;
    return true;
}

} // namespace

std::size_t MetadataStore::shard_index(void* const user_pointer) noexcept {
    return static_cast<std::size_t>(hash_pointer(user_pointer)) &
        (kMetadataShardCount - 1);
}

std::size_t MetadataStore::shard_hash(void* const user_pointer) noexcept {
    return (static_cast<std::size_t>(hash_pointer(user_pointer)) >>
            (kMetadataShardCount == 1 ? 0 : 4)) & (kRecordsPerMetadataShard - 1);
}

std::size_t MetadataStore::find_slot(const Shard& shard,
                                     void* const user_pointer) noexcept {
    if (user_pointer == nullptr) return kRecordsPerMetadataShard;
    const std::size_t start = shard_hash(user_pointer);
    for (std::size_t probe = 0; probe < kRecordsPerMetadataShard; ++probe) {
        const std::size_t index = (start + probe) & (kRecordsPerMetadataShard - 1);
        const auto& record = shard.records[index];
        if (record.lifecycle == LifecycleState::empty) return kRecordsPerMetadataShard;
        if (record.user_pointer == user_pointer) return index;
    }
    return kRecordsPerMetadataShard;
}

bool MetadataStore::insert(const AllocationRecord& input) noexcept {
    return insert(input, nullptr);
}

bool MetadataStore::insert(const AllocationRecord& input,
                          AllocationRecord* const inserted_record) noexcept {
    if (input.user_pointer == nullptr || input.mapping_base == nullptr ||
        input.mapping_size == 0 || !is_power_of_two(input.alignment) ||
        reinterpret_cast<std::uintptr_t>(input.user_pointer) % input.alignment != 0) {
        return false;
    }

    auto& shard = shards_[shard_index(input.user_pointer)];
    std::lock_guard<std::mutex> lock(shard.mutex);
    if (shard.active_allocation_count == kRecordsPerMetadataShard ||
        !reserve_active_bytes(shard.active_requested_bytes, input.requested_size)) {
        return false;
    }

    const std::size_t start = shard_hash(input.user_pointer);
    std::size_t reusable_slot = kRecordsPerMetadataShard;
    for (std::size_t probe = 0; probe < kRecordsPerMetadataShard; ++probe) {
        const std::size_t index = (start + probe) & (kRecordsPerMetadataShard - 1);
        auto& record = shard.records[index];

        if (record.lifecycle == LifecycleState::empty) {
            const std::size_t target = reusable_slot == kRecordsPerMetadataShard
                ? index : reusable_slot;
            auto next = input;
            next.generation = 1;
            next.lifecycle = LifecycleState::allocated;
            if (shard.records[target].lifecycle == LifecycleState::reusable) {
                if (shard.reusable_record_count == 0) {
                    static_cast<void>(release_active_bytes(shard.active_requested_bytes,
                                                           input.requested_size));
                    return false;
                }
                --shard.reusable_record_count;
            }
            shard.records[target] = next;
            ++shard.active_allocation_count;
            if (inserted_record != nullptr) *inserted_record = next;
            return true;
        }

        if (record.user_pointer == input.user_pointer) {
            if (record.lifecycle != LifecycleState::reusable ||
                record.generation == std::numeric_limits<std::uint64_t>::max()) {
                static_cast<void>(release_active_bytes(shard.active_requested_bytes,
                                                       input.requested_size));
                return false;
            }
            auto next = input;
            next.generation = record.generation + 1;
            next.lifecycle = LifecycleState::allocated;
            if (shard.reusable_record_count == 0) {
                static_cast<void>(release_active_bytes(shard.active_requested_bytes,
                                                       input.requested_size));
                return false;
            }
            --shard.reusable_record_count;
            record = next;
            ++shard.active_allocation_count;
            if (inserted_record != nullptr) *inserted_record = next;
            return true;
        }

        if (record.lifecycle == LifecycleState::reusable &&
            reusable_slot == kRecordsPerMetadataShard) {
            reusable_slot = index;
        }
    }

    if (reusable_slot == kRecordsPerMetadataShard || shard.reusable_record_count == 0) {
        static_cast<void>(release_active_bytes(shard.active_requested_bytes,
                                               input.requested_size));
        return false;
    }
    auto next = input;
    next.generation = 1;
    next.lifecycle = LifecycleState::allocated;
    --shard.reusable_record_count;
    shard.records[reusable_slot] = next;
    ++shard.active_allocation_count;
    if (inserted_record != nullptr) *inserted_record = next;
    return true;
}

bool MetadataStore::find(void* const user_pointer,
                         AllocationRecord* const record) const noexcept {
    if (record == nullptr || user_pointer == nullptr) return false;
    const auto& shard = shards_[shard_index(user_pointer)];
    std::lock_guard<std::mutex> lock(shard.mutex);
    const std::size_t index = find_slot(shard, user_pointer);
    if (index == kRecordsPerMetadataShard) return false;
    *record = shard.records[index];
    return true;
}

bool MetadataStore::mark_released(void* const user_pointer) noexcept {
    return mark_released_impl(user_pointer, false, 0, 0);
}

bool MetadataStore::mark_released(void* const user_pointer,
                                  const std::uint64_t expected_generation,
                                  const std::size_t expected_owner_index) noexcept {
    return mark_released_impl(user_pointer, true, expected_generation,
                              expected_owner_index);
}

bool MetadataStore::mark_released_impl(void* const user_pointer,
                                       const bool check_identity,
                                       const std::uint64_t expected_generation,
                                       const std::size_t expected_owner_index) noexcept {
    if (user_pointer == nullptr) return false;
    auto& shard = shards_[shard_index(user_pointer)];
    std::lock_guard<std::mutex> lock(shard.mutex);
    const std::size_t index = find_slot(shard, user_pointer);
    if (index == kRecordsPerMetadataShard) return false;
    auto& record = shard.records[index];
    if (record.lifecycle != LifecycleState::allocated ||
        (check_identity && (record.generation != expected_generation ||
                            record.owner_index != expected_owner_index)) ||
        shard.active_allocation_count == 0 ||
        !release_active_bytes(shard.active_requested_bytes, record.requested_size)) {
        return false;
    }
    --shard.active_allocation_count;
    record.lifecycle = LifecycleState::released;
    return true;
}

bool MetadataStore::mark_quarantined(void* const user_pointer) noexcept {
    if (user_pointer == nullptr) return false;
    auto& shard = shards_[shard_index(user_pointer)];
    std::lock_guard<std::mutex> lock(shard.mutex);
    const std::size_t index = find_slot(shard, user_pointer);
    if (index == kRecordsPerMetadataShard ||
        shard.records[index].lifecycle != LifecycleState::released) return false;
    shard.records[index].lifecycle = LifecycleState::quarantined;
    return true;
}

bool MetadataStore::mark_quarantined(void* const user_pointer,
                                    const std::uint64_t expected_generation,
                                    const std::size_t expected_owner_index) noexcept {
    if (user_pointer == nullptr) return false;
    auto& shard = shards_[shard_index(user_pointer)];
    std::lock_guard<std::mutex> lock(shard.mutex);
    const std::size_t index = find_slot(shard, user_pointer);
    if (index == kRecordsPerMetadataShard) return false;
    auto& record = shard.records[index];
    if (record.lifecycle != LifecycleState::released ||
        record.generation != expected_generation ||
        record.owner_index != expected_owner_index) return false;
    record.lifecycle = LifecycleState::quarantined;
    return true;
}

bool MetadataStore::mark_reusable(void* const user_pointer) noexcept {
    if (user_pointer == nullptr) return false;
    auto& shard = shards_[shard_index(user_pointer)];
    std::lock_guard<std::mutex> lock(shard.mutex);
    const std::size_t index = find_slot(shard, user_pointer);
    if (index == kRecordsPerMetadataShard) return false;
    auto& record = shard.records[index];
    if ((record.lifecycle != LifecycleState::released &&
         record.lifecycle != LifecycleState::quarantined) ||
        shard.reusable_record_count == kRecordsPerMetadataShard) return false;
    record.lifecycle = LifecycleState::reusable;
    ++shard.reusable_record_count;
    return true;
}

bool MetadataStore::mark_reusable_after_fast_release(
    void* const user_pointer,
    const std::uint64_t expected_generation,
    const std::size_t expected_owner_index) noexcept {
    if (user_pointer == nullptr) return false;
    auto& shard = shards_[shard_index(user_pointer)];
    std::lock_guard<std::mutex> lock(shard.mutex);
    const std::size_t index = find_slot(shard, user_pointer);
    if (index == kRecordsPerMetadataShard) return false;
    auto& record = shard.records[index];
    if (record.lifecycle != LifecycleState::allocated ||
        record.generation != expected_generation ||
        record.owner_index != expected_owner_index ||
        shard.active_allocation_count == 0 ||
        shard.reusable_record_count == kRecordsPerMetadataShard ||
        !release_active_bytes(shard.active_requested_bytes, record.requested_size)) {
        return false;
    }
    --shard.active_allocation_count;
    ++shard.reusable_record_count;
    record.lifecycle = LifecycleState::reusable;
    return true;
}

bool MetadataStore::statistics(MetadataStatistics* const result) const noexcept {
    if (result == nullptr) return false;
    std::array<std::unique_lock<std::mutex>, kMetadataShardCount> locks{};
    for (std::size_t index = 0; index < shards_.size(); ++index) {
        locks[index] = std::unique_lock<std::mutex>(shards_[index].mutex);
    }

    MetadataStatistics current{0, 0, 0, kMaximumRecords};
    for (const auto& shard : shards_) {
        if (!core::checked_add(current.active_allocation_count,
                               shard.active_allocation_count,
                               &current.active_allocation_count) ||
            !core::checked_add(current.active_requested_bytes,
                               shard.active_requested_bytes,
                               &current.active_requested_bytes) ||
            !core::checked_add(current.reusable_record_count,
                               shard.reusable_record_count,
                               &current.reusable_record_count)) {
            return false;
        }
    }
    *result = current;
    return true;
}

bool MetadataStore::visit_records(const RecordVisitor visitor,
                                  void* const context) const noexcept {
    if (visitor == nullptr) return false;
    std::array<std::unique_lock<std::mutex>, kMetadataShardCount> locks{};
    for (std::size_t index = 0; index < shards_.size(); ++index) {
        locks[index] = std::unique_lock<std::mutex>(shards_[index].mutex);
    }
    for (const auto& shard : shards_) {
        for (const auto& record : shard.records) {
            if (record.lifecycle != LifecycleState::empty && !visitor(record, context)) {
                return false;
            }
        }
    }
    return true;
}

MetadataStore& global_metadata_store() noexcept {
    static MetadataStore store;
    return store;
}

} // namespace memguard::meta
