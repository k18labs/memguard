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
static_assert(kMaximumRecords < std::numeric_limits<std::uint16_t>::max());
inline constexpr std::uint16_t kNoNode = std::numeric_limits<std::uint16_t>::max();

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

MetadataStore::MetadataStore() {
    reusable_shard_head_.fill(kNoNode);
    reusable_shard_tail_.fill(kNoNode);
    for (std::size_t index = kMaximumRecords; index > 0; --index) {
        const auto node_id = static_cast<std::uint16_t>(index - 1);
        nodes_[node_id].next_free = free_head_;
        free_head_ = node_id;
    }
}

std::size_t MetadataStore::shard_index(void* const user_pointer) noexcept {
    return static_cast<std::size_t>(hash_pointer(user_pointer)) &
        (kMetadataShardCount - 1);
}

std::size_t MetadataStore::shard_hash(void* const user_pointer) noexcept {
    return (static_cast<std::size_t>(hash_pointer(user_pointer)) >>
            (kMetadataShardCount == 1 ? 0 : 4)) & (kMaximumRecords - 1);
}

std::uint16_t MetadataStore::find_node(const Shard& shard, void* const user_pointer) const noexcept {
    auto node_id = shard.buckets[shard_hash(user_pointer)];
    while (node_id != kNoNode) {
        if (nodes_[node_id].record.user_pointer == user_pointer) return node_id;
        node_id = nodes_[node_id].bucket_next;
    }
    return kNoNode;
}

bool MetadataStore::link_node(Shard& shard, const std::uint16_t node_id) noexcept {
    const auto pointer = nodes_[node_id].record.user_pointer;
    const auto start = shard_hash(pointer);
    nodes_[node_id].bucket_previous = kNoNode;
    nodes_[node_id].bucket_next = shard.buckets[start];
    if (nodes_[node_id].bucket_next != kNoNode)
        nodes_[nodes_[node_id].bucket_next].bucket_previous = node_id;
    shard.buckets[start] = node_id;
    return true;
}

void MetadataStore::unlink_node(Shard& shard, const std::uint16_t node_id) noexcept {
    auto& node = nodes_[node_id];
    const auto bucket = shard_hash(node.record.user_pointer);
    if (node.bucket_previous == kNoNode) shard.buckets[bucket] = node.bucket_next;
    else nodes_[node.bucket_previous].bucket_next = node.bucket_next;
    if (node.bucket_next != kNoNode) nodes_[node.bucket_next].bucket_previous = node.bucket_previous;
    node.bucket_previous = node.bucket_next = kNoNode;
}

std::uint16_t MetadataStore::take_free_node() noexcept {
    if (free_head_ == kNoNode) return kNoNode;
    const auto node_id = free_head_;
    free_head_ = nodes_[node_id].next_free;
    nodes_[node_id].next_free = kNoNode;
    nodes_[node_id].in_use = true;
    return node_id;
}

void MetadataStore::return_free_node(const std::uint16_t node_id) noexcept {
    nodes_[node_id].record = AllocationRecord{};
    nodes_[node_id].bucket_previous = nodes_[node_id].bucket_next = kNoNode;
    nodes_[node_id].in_use = false;
    nodes_[node_id].next_free = free_head_;
    free_head_ = node_id;
}

void MetadataStore::push_reusable_node(const std::uint16_t node_id) noexcept {
    nodes_[node_id].next_reusable = kNoNode;
    nodes_[node_id].previous_reusable = reusable_tail_;
    if (reusable_tail_ != kNoNode) nodes_[reusable_tail_].next_reusable = node_id;
    else reusable_head_ = node_id;
    reusable_tail_ = node_id;
    const auto shard = shard_index(nodes_[node_id].record.user_pointer);
    nodes_[node_id].previous_reusable_same_shard = reusable_shard_tail_[shard];
    nodes_[node_id].next_reusable_same_shard = kNoNode;
    if (reusable_shard_tail_[shard] != kNoNode)
        nodes_[reusable_shard_tail_[shard]].next_reusable_same_shard = node_id;
    else reusable_shard_head_[shard] = node_id;
    reusable_shard_tail_[shard] = node_id;
}

void MetadataStore::remove_reusable_node(const std::uint16_t node_id) noexcept {
    const auto previous = nodes_[node_id].previous_reusable;
    const auto next = nodes_[node_id].next_reusable;
    if (previous != kNoNode) nodes_[previous].next_reusable = next;
    else if (reusable_head_ == node_id) reusable_head_ = next;
    if (next != kNoNode) nodes_[next].previous_reusable = previous;
    else if (reusable_tail_ == node_id) reusable_tail_ = previous;
    nodes_[node_id].next_reusable = kNoNode;
    nodes_[node_id].previous_reusable = kNoNode;
    const auto shard = shard_index(nodes_[node_id].record.user_pointer);
    const auto previous_shard = nodes_[node_id].previous_reusable_same_shard;
    const auto next_shard = nodes_[node_id].next_reusable_same_shard;
    if (previous_shard != kNoNode)
        nodes_[previous_shard].next_reusable_same_shard = next_shard;
    else if (reusable_shard_head_[shard] == node_id)
        reusable_shard_head_[shard] = next_shard;
    if (next_shard != kNoNode)
        nodes_[next_shard].previous_reusable_same_shard = previous_shard;
    else if (reusable_shard_tail_[shard] == node_id)
        reusable_shard_tail_[shard] = previous_shard;
    nodes_[node_id].next_reusable_same_shard = kNoNode;
    nodes_[node_id].previous_reusable_same_shard = kNoNode;
}

bool MetadataStore::insert(const AllocationRecord& input) noexcept {
    return insert(input, nullptr);
}

bool MetadataStore::insert(const AllocationRecord& input,
                          AllocationRecord* const inserted_record) noexcept {
    std::lock_guard<std::mutex> pool(pool_mutex_);
    auto record_failure = [this](const unsigned reason) noexcept {
        last_insert_failure_reason_ = reason;
    };
    if (input.user_pointer == nullptr || input.mapping_base == nullptr ||
        input.mapping_size == 0 || !is_power_of_two(input.alignment) ||
        reinterpret_cast<std::uintptr_t>(input.user_pointer) % input.alignment != 0) {
        record_failure(1);
        return false;
    }

    auto& shard = shards_[shard_index(input.user_pointer)];
    std::unique_lock<std::mutex> lock(shard.mutex);
    const auto existing_id = find_node(shard, input.user_pointer);
    if (existing_id != kNoNode) {
        auto& existing = nodes_[existing_id].record;
        if (existing.lifecycle != LifecycleState::reusable) {
            record_failure(21);
            return false;
        }
        if (existing.generation == std::numeric_limits<std::uint64_t>::max()) {
            record_failure(22);
            return false;
        }
        if (shard.reusable_record_count == 0) {
            record_failure(23);
            return false;
        }
        if (!reserve_active_bytes(shard.active_requested_bytes, input.requested_size)) {
            record_failure(24);
            return false;
        }
        auto next = input;
        next.generation = existing.generation + 1;
        next.lifecycle = LifecycleState::allocated;
        remove_reusable_node(existing_id);
        existing = next;
        --shard.reusable_record_count;
        ++shard.active_allocation_count;
        if (inserted_record) *inserted_record = next;
        return true;
    }
    for (auto candidate = reusable_shard_head_[shard_index(input.user_pointer)];
         candidate != kNoNode; candidate = nodes_[candidate].next_reusable_same_shard) {
        if (nodes_[candidate].record.user_pointer != input.user_pointer) continue;
        const auto generation = nodes_[candidate].record.generation;
        if (nodes_[candidate].record.lifecycle != LifecycleState::reusable ||
            generation == std::numeric_limits<std::uint64_t>::max() ||
            shard.reusable_record_count == 0 ||
            !reserve_active_bytes(shard.active_requested_bytes, input.requested_size)) {
            record_failure(3);
            return false;
        }
        remove_reusable_node(candidate);
        unlink_node(shard, candidate);
        --shard.reusable_record_count;
        auto next = input;
        next.generation = generation + 1;
        next.lifecycle = LifecycleState::allocated;
        nodes_[candidate].record = next;
        if (!link_node(shard, candidate)) {
            release_active_bytes(shard.active_requested_bytes, input.requested_size);
            record_failure(4);
            return false;
        }
        ++shard.active_allocation_count;
        if (inserted_record) *inserted_record = next;
        return true;
    }
    // The fixed table is global. Pointer shards own counters and lookup locks,
    // but they do not partition the available node capacity.
    auto node_id = take_free_node();
    if (node_id == kNoNode) {
        // Recycle the oldest reusable record for a distinct address. This
        // bounds stale-pointer history while keeping all live records indexed.
        auto candidate = reusable_head_;
        if (candidate == kNoNode) {
            record_failure(5);
            return false;
        }
        const auto victim_pointer = nodes_[candidate].record.user_pointer;
        const auto victim_index = shard_index(victim_pointer);
        const auto target_index = shard_index(input.user_pointer);
        auto& victim_shard = shards_[victim_index];
        lock.unlock();
        std::unique_lock<std::mutex> first, second;
        if (target_index < victim_index) {
            first = std::unique_lock<std::mutex>(shards_[target_index].mutex);
            second = std::unique_lock<std::mutex>(victim_shard.mutex);
        } else if (target_index > victim_index) {
            first = std::unique_lock<std::mutex>(victim_shard.mutex);
            second = std::unique_lock<std::mutex>(shards_[target_index].mutex);
        } else {
            first = std::unique_lock<std::mutex>(shards_[target_index].mutex);
        }
        auto& target_shard = shards_[target_index];
        if (nodes_[candidate].record.lifecycle != LifecycleState::reusable ||
            find_node(target_shard, input.user_pointer) != kNoNode ||
            victim_shard.reusable_record_count == 0) {
            record_failure(6);
            return false;
        }
        if (!reserve_active_bytes(target_shard.active_requested_bytes, input.requested_size)) {
            record_failure(7);
            return false;
        }
        remove_reusable_node(candidate);
        unlink_node(victim_shard, candidate);
        --victim_shard.reusable_record_count;
        auto next = input;
        next.generation = 1;
        next.lifecycle = LifecycleState::allocated;
        nodes_[candidate].record = next;
        if (!link_node(target_shard, candidate)) {
            release_active_bytes(target_shard.active_requested_bytes, input.requested_size);
            return_free_node(candidate);
            record_failure(8);
            return false;
        }
        ++target_shard.active_allocation_count;
        if (inserted_record) *inserted_record = next;
        return true;
    }
    if (!reserve_active_bytes(shard.active_requested_bytes, input.requested_size)) {
        return_free_node(node_id);
        record_failure(9);
        return false;
    }
    auto next = input; next.generation = 1; next.lifecycle = LifecycleState::allocated;
    nodes_[node_id].record = next;
    if (!link_node(shard, node_id)) {
        return_free_node(node_id);
        release_active_bytes(shard.active_requested_bytes, input.requested_size);
        record_failure(10);
        return false;
    }
    ++shard.active_allocation_count;
    if (inserted_record) *inserted_record = next;
    return true;
}

InsertFailureDiagnostics MetadataStore::last_insert_failure_diagnostics() const noexcept {
    std::lock_guard<std::mutex> pool(pool_mutex_);
    InsertFailureDiagnostics result{};
    result.failure_reason = last_insert_failure_reason_;
    for (const auto& shard : shards_) {
        std::lock_guard<std::mutex> shard_lock(shard.mutex);
        result.active_allocation_count += shard.active_allocation_count;
        result.reusable_record_count += shard.reusable_record_count;
    }
    for (auto node = free_head_; node != kNoNode; node = nodes_[node].next_free)
        ++result.free_node_count;
    return result;
}

bool MetadataStore::find(void* const user_pointer,
                         AllocationRecord* const record) const noexcept {
    if (record == nullptr || user_pointer == nullptr) return false;
    const auto& shard = shards_[shard_index(user_pointer)];
    std::lock_guard<std::mutex> lock(shard.mutex);
    const auto node_id = find_node(shard, user_pointer);
    if (node_id == kNoNode) return false;
    *record = nodes_[node_id].record;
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
    const auto node_id = find_node(shard, user_pointer);
    if (node_id == kNoNode) return false;
    auto& record = nodes_[node_id].record;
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
    const auto node_id = find_node(shard, user_pointer);
    if (node_id == kNoNode || nodes_[node_id].record.lifecycle != LifecycleState::released) return false;
    nodes_[node_id].record.lifecycle = LifecycleState::quarantined;
    return true;
}

bool MetadataStore::mark_quarantined(void* const user_pointer,
                                    const std::uint64_t expected_generation,
                                    const std::size_t expected_owner_index) noexcept {
    if (user_pointer == nullptr) return false;
    auto& shard = shards_[shard_index(user_pointer)];
    std::lock_guard<std::mutex> lock(shard.mutex);
    const auto node_id = find_node(shard, user_pointer);
    if (node_id == kNoNode) return false;
    auto& record = nodes_[node_id].record;
    if (record.lifecycle != LifecycleState::released ||
        record.generation != expected_generation ||
        record.owner_index != expected_owner_index) return false;
    record.lifecycle = LifecycleState::quarantined;
    return true;
}

bool MetadataStore::mark_reusable(void* const user_pointer) noexcept {
    if (user_pointer == nullptr) return false;
    std::lock_guard<std::mutex> pool(pool_mutex_);
    auto& shard = shards_[shard_index(user_pointer)];
    std::lock_guard<std::mutex> lock(shard.mutex);
    const auto node_id = find_node(shard, user_pointer);
    if (node_id == kNoNode) return false;
    auto& record = nodes_[node_id].record;
    if ((record.lifecycle != LifecycleState::released &&
         record.lifecycle != LifecycleState::quarantined) ||
        shard.reusable_record_count >= kMaximumRecords) return false;
    record.lifecycle = LifecycleState::reusable;
    ++shard.reusable_record_count;
    push_reusable_node(node_id);
    return true;
}

bool MetadataStore::mark_reusable_after_fast_release(
    void* const user_pointer,
    const std::uint64_t expected_generation,
    const std::size_t expected_owner_index) noexcept {
    if (user_pointer == nullptr) return false;
    std::lock_guard<std::mutex> pool(pool_mutex_);
    auto& shard = shards_[shard_index(user_pointer)];
    std::lock_guard<std::mutex> lock(shard.mutex);
    const auto node_id = find_node(shard, user_pointer);
    if (node_id == kNoNode) return false;
    auto& record = nodes_[node_id].record;
    if (record.lifecycle != LifecycleState::allocated ||
        record.generation != expected_generation ||
        record.owner_index != expected_owner_index ||
        shard.active_allocation_count == 0 ||
        shard.reusable_record_count >= kMaximumRecords ||
        !release_active_bytes(shard.active_requested_bytes, record.requested_size)) {
        return false;
    }
    --shard.active_allocation_count;
    ++shard.reusable_record_count;
    record.lifecycle = LifecycleState::reusable;
    push_reusable_node(node_id);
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
    for (const auto& node : nodes_) {
        if (node.in_use && !visitor(node.record, context)) return false;
    }
    return true;
}

MetadataStore& global_metadata_store() noexcept {
    static MetadataStore store;
    return store;
}

} // namespace memguard::meta
