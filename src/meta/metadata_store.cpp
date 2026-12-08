#include "memguard/meta/metadata_store.hpp"

#include "memguard/core/checked_math.hpp"

#include <limits>

namespace memguard::meta {
namespace {

static_assert((kMaximumRecords & (kMaximumRecords - 1)) == 0,
              "metadata capacity must be a power of two");

bool is_power_of_two(const std::size_t value) noexcept {
    return value != 0 && (value & (value - 1)) == 0;
}

std::size_t hash_pointer(void* const pointer) noexcept {
    std::uintptr_t value = reinterpret_cast<std::uintptr_t>(pointer);
    value ^= value >> 33;
    value *= static_cast<std::uintptr_t>(0xff51afd7ed558ccdULL);
    value ^= value >> 33;
    value *= static_cast<std::uintptr_t>(0xc4ceb9fe1a85ec53ULL);
    value ^= value >> 33;
    return static_cast<std::size_t>(value) & (kMaximumRecords - 1);
}

} // namespace

bool MetadataStore::insert(const AllocationRecord& input) noexcept {
    if (input.user_pointer == nullptr || input.mapping_base == nullptr ||
        input.mapping_size == 0 || !is_power_of_two(input.alignment) ||
        reinterpret_cast<std::uintptr_t>(input.user_pointer) % input.alignment != 0) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t next_active_bytes = 0;
    if (active_allocation_count_ == std::numeric_limits<std::size_t>::max() ||
        !core::checked_add(active_requested_bytes_, input.requested_size, &next_active_bytes)) {
        return false;
    }
    const std::size_t start = hash_pointer(input.user_pointer);
    std::size_t reusable_slot = kMaximumRecords;

    for (std::size_t probe = 0; probe < kMaximumRecords; ++probe) {
        const std::size_t index = (start + probe) & (kMaximumRecords - 1);
        auto& record = records_[index];

        if (record.lifecycle == LifecycleState::empty) {
            const std::size_t target = reusable_slot == kMaximumRecords ? index : reusable_slot;
            auto next = input;
            next.generation = 1;
            next.lifecycle = LifecycleState::allocated;
            if (records_[target].lifecycle == LifecycleState::reusable) {
                if (reusable_record_count_ == 0) return false;
                --reusable_record_count_;
            }
            records_[target] = next;
            ++active_allocation_count_;
            active_requested_bytes_ = next_active_bytes;
            return true;
        }

        if (record.user_pointer == input.user_pointer) {
            if (record.lifecycle != LifecycleState::reusable ||
                record.generation == std::numeric_limits<std::uint64_t>::max()) {
                return false;
            }
            auto next = input;
            next.generation = record.generation + 1;
            next.lifecycle = LifecycleState::allocated;
            if (reusable_record_count_ == 0) return false;
            --reusable_record_count_;
            record = next;
            ++active_allocation_count_;
            active_requested_bytes_ = next_active_bytes;
            return true;
        }

        if (record.lifecycle == LifecycleState::reusable &&
            reusable_slot == kMaximumRecords) {
            reusable_slot = index;
        }
    }

    if (reusable_slot == kMaximumRecords) {
        return false;
    }
    auto next = input;
    next.generation = 1;
    next.lifecycle = LifecycleState::allocated;
    if (reusable_record_count_ == 0) return false;
    --reusable_record_count_;
    records_[reusable_slot] = next;
    ++active_allocation_count_;
    active_requested_bytes_ = next_active_bytes;
    return true;
}

std::size_t MetadataStore::find_slot(void* const user_pointer) const noexcept {
    if (user_pointer == nullptr) {
        return kMaximumRecords;
    }
    const std::size_t start = hash_pointer(user_pointer);
    for (std::size_t probe = 0; probe < kMaximumRecords; ++probe) {
        const std::size_t index = (start + probe) & (kMaximumRecords - 1);
        const auto& record = records_[index];
        if (record.lifecycle == LifecycleState::empty) {
            return kMaximumRecords;
        }
        if (record.user_pointer == user_pointer) {
            return index;
        }
    }
    return kMaximumRecords;
}

bool MetadataStore::find(void* const user_pointer,
                         AllocationRecord* const record) const noexcept {
    if (record == nullptr || user_pointer == nullptr) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    const std::size_t index = find_slot(user_pointer);
    if (index == kMaximumRecords) {
        return false;
    }
    *record = records_[index];
    return true;
}

bool MetadataStore::mark_released(void* const user_pointer) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::size_t index = find_slot(user_pointer);
    if (index == kMaximumRecords || records_[index].lifecycle != LifecycleState::allocated) {
        return false;
    }
    if (active_allocation_count_ == 0 ||
        records_[index].requested_size > active_requested_bytes_) return false;
    --active_allocation_count_;
    active_requested_bytes_ -= records_[index].requested_size;
    records_[index].lifecycle = LifecycleState::released;
    return true;
}

bool MetadataStore::mark_quarantined(void* const user_pointer) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::size_t index = find_slot(user_pointer);
    if (index == kMaximumRecords || records_[index].lifecycle != LifecycleState::released) {
        return false;
    }
    records_[index].lifecycle = LifecycleState::quarantined;
    return true;
}

bool MetadataStore::mark_reusable(void* const user_pointer) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::size_t index = find_slot(user_pointer);
    if (index == kMaximumRecords ||
        (records_[index].lifecycle != LifecycleState::released &&
         records_[index].lifecycle != LifecycleState::quarantined) ||
        reusable_record_count_ == std::numeric_limits<std::size_t>::max()) {
        return false;
    }
    records_[index].lifecycle = LifecycleState::reusable;
    ++reusable_record_count_;
    return true;
}

bool MetadataStore::statistics(MetadataStatistics* const result) const noexcept {
    if (result == nullptr) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    MetadataStatistics current{active_allocation_count_, active_requested_bytes_,
                               reusable_record_count_, kMaximumRecords};
    *result = current;
    return true;
}

bool MetadataStore::visit_records(const RecordVisitor visitor,
                                 void* const context) const noexcept {
    if (visitor == nullptr) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& record : records_) {
        if (record.lifecycle != LifecycleState::empty && !visitor(record, context)) {
            return false;
        }
    }
    return true;
}

MetadataStore& global_metadata_store() noexcept {
    static MetadataStore store;
    return store;
}

} // namespace memguard::meta
